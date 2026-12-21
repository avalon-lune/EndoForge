# SPDX-License-Identifier: Apache-2.0
"""Synthetic patch, constitutive and static-equilibrium checks."""

import unittest
from pathlib import Path

import numpy as np

from colon.examples.indentation import Sample, simulate
from colon.mechanics.contact import (
    ContactPatch, build_patch, material_frame, normal_kernel, tetrahedral_kernel, thickness_field,
)
from colon.mechanics.memory import MaxwellAttachment, WallRecovery
from colon.mechanics.support import balance_bed, bearing_force, prestress, ritz_basis


class PatchTests(unittest.TestCase):
    def test_plane_wave_and_uniform_load(self):
        # For a wave along x the strain is longitudinal in x and shear in y,z.
        n, h, mu, lam = 12, 2.0, 0.005 / 2.8, 0.005 * 0.4 / (1.4 * 0.2)
        kernel = tetrahedral_kernel(n, h)
        spectrum = np.fft.fftn(kernel, axes=(0, 1, 2))
        for mode in (0, 1, 4):
            w = (2*np.sin(np.pi * mode / n) / h)**2
            shear = h**3 * mu * (0.018 + w + w**2)
            longitudinal = shear + h**3 * (lam + mu) * w
            expected = np.diag(1 / np.array([longitudinal, shear, shear]))
            np.testing.assert_allclose(spectrum[mode, 0, 0], expected, atol=1e-11)

    def test_zero_mean_positive_wall_spectrum(self):
        frame = material_frame([0, 1, 1], [0, 1, 1])
        np.testing.assert_allclose(frame.T @ frame, np.eye(3), atol=1e-14)
        local = normal_kernel(12, 2, frame, 1.0)
        np.testing.assert_allclose(local.sum(axis=(0, 1, 2)), 0, atol=2e-12)
        spectrum = np.fft.fftn(local, axes=(0, 1, 2))
        self.assertGreaterEqual(np.linalg.eigvalsh(spectrum).min(), -1e-12)
        np.testing.assert_allclose(normal_kernel(12, 2, frame, 2.0), local / 2**1.45)
        self.assertEqual(thickness_field([0, 0, 0], heterogeneity=0), 1)

    def test_projected_sites_and_complementarity(self):
        patch = build_patch([[0, 0, 0], [1.5, 1, 0], [-3, 0, 0]], cells=12)
        np.testing.assert_allclose(patch.compliance, patch.compliance.T)
        self.assertGreater(np.linalg.eigvalsh(patch.compliance).min(), 0)
        result = patch.step([0.1, 0.1, -0.2], 1/480)
        self.assertTrue(np.all(result.force_n[:2] > 0))
        self.assertEqual(result.force_n[2], 0)
        self.assertGreaterEqual(result.gap_mm.min(), -1e-10)
        np.testing.assert_allclose(result.force_n * result.gap_mm, 0, atol=1e-10)
        # Open all sites. The remaining displacement follows implicit decay.
        released = patch.step(-10, 1/480)
        np.testing.assert_allclose(released.force_n, 0)
        np.testing.assert_allclose(released.displacement_mm,
                                   result.displacement_mm / (1 + 1 / (480 * 0.065)))

    def test_one_site_and_failed_solve(self):
        patch = ContactPatch([[12]], retardation_s=0.1)
        with self.assertRaises(ArithmeticError):
            patch.step(1, 0.1, max_sweeps=0)
        result = patch.step(1, 0.1, tool_mm_n=2)
        np.testing.assert_allclose(result.force_n, [1/8])
        np.testing.assert_allclose(result.displacement_mm, [0.75])
        with self.assertRaises(ValueError):
            patch.step(0, -1)
        with self.assertRaises(ValueError):
            material_frame([0, 0, 0], [0, 0, 1])

    def test_indentation_checkpoints(self):
        path = Path(__file__).parents[1] / "examples" / "indentation_reference.csv"
        reference = np.genfromtxt(path, delimiter=",", names=True)
        self.assertEqual(reference.dtype.names, Sample._fields)
        trace = simulate()
        self.assertEqual(len(trace), 961)
        np.testing.assert_allclose(trace[::120], reference.tolist(), rtol=1e-10, atol=1e-12)
        self.assertGreater(trace[120].force_n, trace[240].force_n)
        self.assertEqual(trace[360].force_n, 0)
        self.assertGreater(trace[360].slow, trace[360].fast)
        self.assertLess(simulate(thickness=0.8)[120].force_n, trace[120].force_n)


class MemoryTests(unittest.TestCase):
    def test_implicit_attachment_energy_and_recruitment(self):
        port = MaxwellAttachment(2, 0.1)
        port.step([0, 0, 0], 0.1, recruit=False)
        recruited = port.step([3, 0, 0], 0.1)
        self.assertEqual(recruited.energy_nmm, 0)
        first = port.step([4, 0, 0], 0.1)
        np.testing.assert_allclose(first.force_n, [1, 0, 0])
        energy = first.energy_nmm
        self.assertAlmostEqual(first.work_nmm, energy + first.loss_nmm)
        for seat in ([4, 0, 0], [3, 1, 0], [-2, 0, 3]):
            record = port.step(seat, 0.1)
            self.assertGreaterEqual(record.loss_nmm, 0)
            self.assertAlmostEqual(record.work_nmm, record.energy_nmm - energy + record.loss_nmm)
            energy = record.energy_nmm

    def test_woodbury_matches_direct_inverse(self):
        port = MaxwellAttachment(0.1, 0.15)
        rng = np.random.default_rng(13)
        h = rng.normal(size=(3, 5))
        a = np.diag(np.arange(1, 6))
        true = np.linalg.inv(np.linalg.inv(a) + port.effective_stiffness(0.01) * (h.T @ h))
        np.testing.assert_allclose(port.condensed_mobility(a, h, 0.01), true, atol=1e-13)

    def test_unloading_matches_two_exponentials(self):
        wall = WallRecovery([0.8, 1.2])
        wall.step([0.5, 1.0], 0.1)
        state = np.stack((wall.fast, wall.slow))
        for _ in range(10):
            mixed = wall.step(0.0, 0.01)
        expected = state * np.exp(-0.1 / wall.tau_s)
        np.testing.assert_allclose([wall.fast, wall.slow], expected)
        np.testing.assert_allclose(mixed, [0.62, 0.38] @ expected)


class SupportTests(unittest.TestCase):
    def test_ritz_derivatives_in_taper(self):
        points = np.array([[2, 0, -81], [-2, 3, -105], [1, 1, -140]], float)
        modes = [[0, 0, -96, 20, 21, 22, 1, 0.2, 0.3, 0.1]]
        values, grad = ritz_basis(points, modes)
        self.assertEqual(values[-1, 0], 0)
        for i, dx in enumerate(1e-4 * np.eye(3)):
            diff = ritz_basis(points + dx, modes)[0] - ritz_basis(points - dx, modes)[0]
            np.testing.assert_allclose(diff / 2e-4, grad[..., i], atol=1e-10)

    def test_bed_matches_force_and_first_moment(self):
        x = np.array([[1, 0, -1], [0, 1, -2], [-1, 0, -3], [0, -1, -2], [1, 1, -1]])
        normal = [-0.9, -0.7, -1, -0.8, 0.8]
        force = balance_bed(x, normal, np.ones(5), 2, [0.2, -0.2])
        self.assertTrue(np.all(force[:4] > 0))
        self.assertEqual(force[4], 0)
        self.assertAlmostEqual(force.sum(), 2)
        np.testing.assert_allclose(force @ x[:, :2], [0.4, -0.4])
        with self.assertRaises(ArithmeticError):
            balance_bed(x, normal, np.ones(5), 2, [2, 0])

    def test_tensor_reconstruction_and_incompatible_load(self):
        # Two coincident integration points with an identity gradient have
        # equal optimal stress, regardless of their volumes.
        g = np.stack([np.eye(3), np.eye(3)])
        stress = np.array([[1, 0.2, 0], [0.2, 0, -0.1], [0, -0.1, 3]])
        recovered, load, stiffness = prestress(g, [1, 3], 4*stress)
        np.testing.assert_allclose(recovered, [stress, stress], atol=1e-14)
        np.testing.assert_allclose(load, 4*stress, atol=1e-14)
        np.testing.assert_allclose(stiffness, 4*stress, atol=1e-14)
        with self.assertRaises(ArithmeticError):
            prestress(g, [1, 3], np.triu(stress))

    def test_open_bearing_has_no_tension(self):
        np.testing.assert_allclose(bearing_force([0, 0, 0], 0.15, 0.1), [0, 0, 0.05])
        np.testing.assert_allclose(bearing_force([0, 0, 1], 0.15, 0.1), 0)
        self.assertGreater(bearing_force([0.1, 0, 0], 0.15, 0.1)[0], 0)


if __name__ == "__main__":
    unittest.main()
