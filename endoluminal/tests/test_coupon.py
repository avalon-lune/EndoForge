# SPDX-License-Identifier: Apache-2.0
"""Numerical checks for the synthetic P1 compression experiment."""

import unittest
from dataclasses import replace

import numpy as np

from endoluminal.examples.compression import verify
from endoluminal.mechanics.coupon import (
    LAYERS,
    RADIAL_KPA,
    _Coupon,
    _History,
    _ramp,
    simulate,
)


class CompressionTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.slow = simulate(0.01)
        cls.fast = simulate(1.0)

    def test_both_reference_curves(self):
        for curve, start, end in (
            (self.slow, -1.2464579484, 37.6216607308),
            (self.fast, -2.2846825871, 228.5628535247),
        ):
            with self.subTest(rate=curve.rate_per_s):
                self.assertLessEqual(verify(curve), 1e-7)
                self.assertEqual(curve.stretches.shape, (241, 10))
                # A reset or an extra step at the turning point changes this value.
                self.assertAlmostEqual(curve.stress_kpa[0], start, delta=1e-7)
                self.assertAlmostEqual(curve.stress_kpa[-1], end, delta=1e-7)

    def test_volume_and_prescribed_thickness(self):
        fractions = np.loadtxt(LAYERS, delimiter=",", skiprows=1, usecols=0)
        for curve in (self.slow, self.fast):
            with self.subTest(rate=curve.rate_per_s):
                self.assertGreater(curve.min_j_all_steps, 0)
                self.assertLessEqual(curve.min_j_all_steps, curve.volume_ratios.min())
                self.assertTrue(np.all(curve.stretches > 0))
                np.testing.assert_allclose(
                    curve.stretches[:, 2:] @ fractions, 1 - curve.compression,
                    rtol=0, atol=2e-9,
                )

    def test_reference_rejects_interior_error(self):
        for offset in (1.0, np.nan):
            stress = self.fast.stress_kpa.copy()
            stress[119] += offset
            with self.assertRaises(ValueError):
                verify(replace(self.fast, stress_kpa=stress))

    def test_intermediate_rate_has_no_reference(self):
        intermediate = simulate(0.1)
        self.assertLess(self.slow.stress_kpa[-1], intermediate.stress_kpa[-1])
        self.assertLess(intermediate.stress_kpa[-1], self.fast.stress_kpa[-1])
        with self.assertRaisesRegex(ValueError, "No reference"):
            verify(intermediate)

    def test_failure_does_not_return_a_partial_curve(self):
        with self.assertRaisesRegex(ArithmeticError, "Newton solver failed"):
            simulate(1.0, max_iterations=1)
        for rate in (0.0, -1.0, np.nan, np.inf):
            with self.subTest(rate=rate), self.assertRaises(ValueError):
                simulate(rate)

    def test_units_and_memory(self):
        self.assertEqual(RADIAL_KPA, 23000.0)
        decay, gain = _ramp(0.25, 0.62)
        self.assertAlmostEqual(decay, np.exp(-0.25 / 0.62))
        self.assertAlmostEqual(gain, 0.62 * (1 - decay) / 0.25)

    def test_consistent_tangent_at_fixed_history(self):
        # Keep all trial states away from the one-sided branch thresholds.
        model = _Coupon(0.025)
        old = model.response(np.r_[1.38, 1.52, np.full(8, 0.47)], _History.at_rest())[-1]
        x = np.r_[1.42, 1.56, np.linspace(0.41, 0.44, 8)]
        _, tangent, _, _ = model.response(x, old)
        step = 1e-6
        differences = []
        for delta in step * np.eye(len(x)):
            plus = model.response(x + delta, old)[0]
            minus = model.response(x - delta, old)[0]
            differences.append((plus - minus) / (2 * step))
        np.testing.assert_allclose(tangent, np.array(differences).T, rtol=1e-7, atol=1e-7)
        with self.assertRaisesRegex(ArithmeticError, "positive"):
            model.response(-x, old)


if __name__ == "__main__":
    unittest.main()
