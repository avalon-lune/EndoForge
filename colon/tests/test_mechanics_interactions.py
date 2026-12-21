# SPDX-License-Identifier: Apache-2.0
"""Contact interruption, sliding and causal replay on synthetic measurements."""

import unittest

import numpy as np

from colon.interactions.friction import JawContact, JawHistory
from colon.interactions.guard import Observation, ReplayGuard


def contact(jaw, dx, *, force=1, normal=(0, 0, 1)):
    return JawContact(17, jaw, normal, force, (dx, 0, 0))


class FrictionTests(unittest.TestCase):
    def test_stick_slide_and_energy(self):
        model = JawHistory(mu=0.5, compliance_mm_n=0.1)
        first = model.step(0, [contact(0, 0.04)])
        np.testing.assert_allclose(first.force_n[0], [-0.4, 0, 0])
        np.testing.assert_allclose(first.slip_mm, 0)
        slip = model.step(1, [contact(0, 0.03)])
        np.testing.assert_allclose(slip.force_n[0], [-0.5, 0, 0])
        np.testing.assert_allclose(slip.slip_mm[0], [0.02, 0, 0])
        self.assertAlmostEqual(first.stored_nmm + slip.work_nmm, slip.stored_nmm + slip.loss_nmm)
        lost = model.step(2, [])
        self.assertEqual(lost.loss_nmm, slip.stored_nmm)
        self.assertEqual(lost.stored_nmm, 0)

    def test_jaw_identity_and_interruption(self):
        model = JawHistory(mu=1, compliance_mm_n=1)
        model.step(5, [contact(0, 0.1), contact(1, -0.2)])
        reverse_order = model.step(6, [contact(1, 0), contact(0, 0)])
        np.testing.assert_allclose(reverse_order.force_n[:, 0], [0.2, -0.1])
        model.step(7, [contact(1, 0, force=0)])
        restored = model.step(8, [contact(0, 0), contact(1, 0)])
        np.testing.assert_allclose(restored.force_n, 0)
        model.step(9, [contact(0, 0.1)])
        np.testing.assert_allclose(model.step(11, [contact(0, 0)]).force_n, 0)
        with self.assertRaises(ValueError):
            model.step(12, [contact(1, 0), contact(1, 0)])

    def test_rotated_normal_reprojects_memory(self):
        model = JawHistory(mu=1, compliance_mm_n=1)
        model.step(0, [contact(0, 0.1)])
        turned = model.step(1, [contact(0, 0, normal=(1, 0, 0))])
        np.testing.assert_allclose(turned.force_n, 0)
        self.assertAlmostEqual(turned.loss_nmm, 0.005)


def grasped(k, travel=0.0):
    return Observation(k, (0.09, 0.08), (0.07, 0.065), 8.0, 0, travel)


def free(k):
    return Observation(k, (0, 0), (0, 0), 12.0, 0.2)


class GuardTests(unittest.TestCase):
    def preload(self, n):
        guard = ReplayGuard()
        self.assertTrue(guard.allow(0, "close"))
        for k in range(1, n):
            self.assertTrue(guard.allow(k, "close", grasped(k - 1)))
        return guard

    def release(self):
        guard = self.preload(24)
        self.assertTrue(guard.allow(24, "pull", grasped(23)))
        self.assertTrue(guard.allow(25, "hold", grasped(24, 0.3)))
        self.assertTrue(guard.allow(26, "release", grasped(25, 0.05)))
        return guard

    def test_last_result_consumed_once(self):
        guard = self.release()
        for k in range(27, 50):
            self.assertTrue(guard.allow(k, "release", free(k - 1)))
        self.assertTrue(guard.allow(50, "withdraw", free(49)))
        self.assertTrue(guard.finish(free(50)))
        self.assertEqual(guard.accepted, 51)
        self.assertFalse(guard.finish(free(50)))

    def test_preload_must_be_consecutive_and_failure_latches(self):
        guard = self.preload(23)
        self.assertFalse(guard.allow(23, "pull", grasped(22)))
        self.assertIn("preload", guard.reason)
        self.assertFalse(guard.allow(23, "close", grasped(22)))
        self.assertEqual(guard.accepted, 23)
        guard = self.preload(23)
        self.assertTrue(guard.allow(23, "close", free(22)))
        self.assertFalse(guard.allow(24, "pull", grasped(23)))

    def test_slip_blocks_next_step(self):
        guard = self.preload(24)
        self.assertTrue(guard.allow(24, "pull", grasped(23)))
        self.assertTrue(guard.allow(25, "pull", grasped(24, 0.5)))
        self.assertFalse(guard.allow(26, "hold", grasped(25, 0.11)))
        self.assertIn("sliding", guard.reason)
        self.assertEqual(guard.accepted, 26)

    def test_no_withdrawal_on_23_clear_steps(self):
        guard = self.release()
        for k in range(27, 49):
            self.assertTrue(guard.allow(k, "release", free(k - 1)))
        self.assertFalse(guard.allow(49, "withdraw", free(48)))
        self.assertEqual(guard.clearance, 23)

    def test_no_jaw_switch_during_residual_contact(self):
        guard = self.release()
        left = Observation(26, (0.01, 0), (0, 0), 12, 0)
        right = Observation(27, (0, 0.01), (0, 0), 12, 0)
        self.assertTrue(guard.allow(27, "release", left))
        self.assertFalse(guard.allow(28, "release", right))

    def test_measurement_order_and_premature_retreat(self):
        self.assertFalse(self.preload(2).allow(2, "close", grasped(0)))
        self.assertFalse(self.preload(2).allow(2, "close", grasped(1), retreat_mm=0.01))
        self.assertFalse(self.preload(2).allow(2, "close", grasped(1, np.nan)))


if __name__ == "__main__":
    unittest.main()
