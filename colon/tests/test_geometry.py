# SPDX-License-Identifier: Apache-2.0
"""Independent checks of the paired section, sheet energy and wall response."""

import unittest

import numpy as np

from colon.model.fibers import Fibers
from colon.model.reactions import interval_means, return_loads
from colon.model.section import paired_section
from colon.model.shell import Shell


class SectionChecks(unittest.TestCase):
    def setUp(self):
        self.x = np.array([[0, 0, 0], [2, 0, 0], [0, 1, 0], [2, 1, 0]], float)
        self.f = np.array([[0, 1, 3], [0, 3, 2]])
        self.s = paired_section(self.x + [0, 0, 0.3], self.x - [0, 0, 0.3], self.f)
        self.d = np.tile([1.0, 0.0, 0.0], (len(self.x), 1))

    def test_director_shear_floor_linear_integration_and_mass(self):
        separation = np.array([[0.2, 1, 0.01], [0, 0, 0.2], [1, 0, 0.4], [0, 1, 0.6]])
        s = paired_section(self.x + separation / 2, self.x - separation / 2, self.f)
        np.testing.assert_allclose(s.mid_mm, self.x)
        np.testing.assert_allclose(s.thickness_mm, [0.06, 0.2, 0.4, 0.6])
        volumes = np.array([0.86, 1.06]) / 3
        np.testing.assert_allclose(s.face_volume_mm3, volumes)
        self.assertAlmostEqual(s.volume_mm3.sum(), volumes.sum())
        self.assertAlmostEqual(s.mass_kg(1000).sum(), volumes.sum() * 1e-6, places=15)
        self.assertEqual(len(s.hinges), 1)
        self.assertAlmostEqual(s.area_mm2.sum(), 2.0)

    def test_reversed_winding_preserves_upper_and_lower(self):
        upper, lower = self.x + [0, 0, 0.3], self.x - [0, 0, 0.3]
        reversed_faces = self.f[:, ::-1].copy()
        section = paired_section(upper, lower, reversed_faces)
        np.testing.assert_array_equal(reversed_faces, self.f[:, ::-1])
        solver = Shell(section, self.d)
        top, bottom = solver.skins(self.x, np.ones(len(self.f)))
        np.testing.assert_allclose(top, upper)
        np.testing.assert_allclose(bottom, lower)
        np.testing.assert_array_equal(section.hinges, self.s.hinges)

    def test_separate_components_choose_their_own_orientation(self):
        mid = np.vstack((self.x, self.x + [3, 0, 1]))
        upper, lower = mid + [0, 0, 0.3], mid - [0, 0, 0.3]
        faces = np.vstack((self.f, self.f[:, ::-1] + len(self.x)))
        section = paired_section(upper, lower, faces)
        np.testing.assert_allclose(section.normal[:, 2], 1)
        solver = Shell(section, np.vstack((self.d, self.d)))
        top, bottom = solver.skins(mid, np.ones(len(faces)))
        np.testing.assert_allclose(top, upper)
        np.testing.assert_allclose(bottom, lower)

    def test_crossed_pairs_are_rejected(self):
        upper, lower = self.x + [0, 0, 0.3], self.x - [0, 0, 0.3]
        upper[0], lower[0] = lower[0].copy(), upper[0].copy()
        with self.assertRaisesRegex(ValueError, "cross within one sheet"):
            paired_section(upper, lower, self.f)

    def test_invalid_topology(self):
        for bad in ([[0, 1, 3], [0, 2, 3]], [[0, 1, 4]], [[0, 1, 1]], [[0, 1, 2]]):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                paired_section(self.x, self.x - [0, 0, 1], bad)

    def test_taut_families_and_objectivity(self):
        bundle = Fibers(self.s, self.d, modulus_kPa=12)
        compressed = bundle.evaluate(self.x * 0.8)
        np.testing.assert_array_equal(compressed.force_N, 0.0)
        loaded = self.x * [1.25, 1, 1]
        state = bundle.evaluate(loaded)
        self.assertGreater(state.energy_mJ[0], 0)
        self.assertEqual(state.energy_mJ[1], 0)
        rotated = bundle.evaluate(loaded[:, [2, 0, 1]] + [1, 5, -2])
        np.testing.assert_allclose(rotated.energy_mJ, state.energy_mJ, atol=1e-16)
        np.testing.assert_allclose(rotated.force_N, state.force_N[:, [2, 0, 1]], atol=1e-16)

    def test_analytic_forces_are_negative_energy_gradients(self):
        # Simultaneous shear, biaxial stretch and a finite hinge rotation.
        y = self.x * [1.21, 1.18, 1]
        y[2] += [-0.16, 0.04, 0.25]
        y[3, 2] = -0.26
        shell = Shell(self.s, self.d, modulus_kPa=24)
        state = shell.evaluate(y)
        self.assertGreater(state.bending_mJ, 0)
        self.assertTrue(np.all(state.fibers_mJ > 0))
        self.assertTrue(np.all(state.thickness_ratio < 1))
        for direction in np.eye(y.size).reshape(-1, *y.shape):
            delta = 1e-6 * direction
            measured = (shell.evaluate(y - delta).energy_mJ
                        - shell.evaluate(y + delta).energy_mJ) / 2e-6
            self.assertAlmostEqual(measured, np.sum(state.force_N * direction), delta=2e-11)
        np.testing.assert_allclose(state.force_N.sum(axis=0), 0, atol=2e-16)
        np.testing.assert_allclose(np.cross(y, state.force_N).sum(axis=0), 0, atol=2e-16)

    def test_loaded_static_solution_and_skin_offsets(self):
        solver = Shell(self.s, self.d)
        fixed = self.x[:, 0] == 0
        load = np.zeros_like(self.x)
        load[~fixed, 0] = 0.00015
        state = solver.solve(self.x, fixed, external_N=load, tolerance_N=1e-9)
        np.testing.assert_array_equal(state.xyz_mm[fixed], self.x[fixed])
        self.assertTrue(np.all(state.xyz_mm[~fixed, 0] > self.x[~fixed, 0]))
        np.testing.assert_allclose((state.support_N + load).sum(axis=0), 0, atol=2e-9)
        upper, lower = solver.skins(state.xyz_mm, state.response.thickness_ratio)
        np.testing.assert_allclose((upper + lower) / 2, state.xyz_mm)
        self.assertTrue(np.all((upper - lower)[:, 2] < 0.6))
        with self.assertRaises(RuntimeError):
            solver.solve(self.x, fixed, external_N=load, max_iterations=1, tolerance_N=1e-12)


class TransferChecks(unittest.TestCase):
    def test_impulse_preservation_across_unaligned_intervals(self):
        source = np.array([0, 0.02, 0.05, 0.1])
        target = np.array([0, 0.01, 0.04, 0.1])
        values = np.array([[2, 1], [5, -2], [1, 0]])
        average = interval_means(values, source, target)
        np.testing.assert_allclose(average[1], [4, -1])
        np.testing.assert_allclose(np.diff(target) @ average, np.diff(source) @ values)
        with self.assertRaises(ValueError):
            interval_means(values, source, [0.0, 0.08])

    def test_adjoint_work_and_rigid_projection(self):
        x = np.array([[0, 0, 0], [0, 2, 0], [1, 0, 0.2], [1, 1, 0.3]], float)
        a = np.array([1, 3, 2, 1], float)
        ids = np.array([[0, 1, 3], [0, 2, 3]])
        weights = np.array([[0.7, 0, 0.3], [0.35, 0.55, 0.1]])
        increment = np.array([[0.1, 0.3, -0.1], [-0.1, 0, 0.2]])
        preload = np.ones_like(increment)
        state = return_loads(x, a, ids, weights, preload + increment, preload_N=preload)
        motion = np.sin(1.8 * x)
        samples = (motion[ids] * weights[:, :, None]).sum(axis=1)
        self.assertAlmostEqual(np.sum(samples * increment), np.sum(motion * state.mapped_N))
        self.assertGreater(np.linalg.norm(state.local_N), 0)
        np.testing.assert_allclose(state.local_N.sum(axis=0), 0, atol=1e-15)
        np.testing.assert_allclose(np.cross(x, state.local_N).sum(axis=0), 0, atol=1e-15)
        np.testing.assert_allclose(state.carrier_N + state.local_N, state.mapped_N, atol=1e-15)
        self.assertAlmostEqual(np.sum(state.local_N * state.carrier_N / a[:, None]), 0)
        with self.assertRaises(ValueError):
            return_loads(np.zeros_like(x), a, ids, weights, increment)


if __name__ == "__main__":
    unittest.main()
