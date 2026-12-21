# SPDX-License-Identifier: Apache-2.0
"""Causal checks for one prescribed, two-jaw grasp in an offline replay.

All thresholds reproduce simulation settings. They have no clinical calibration.
"""

from dataclasses import dataclass
from math import isfinite


@dataclass(frozen=True)
class Observation:
    """A completed solve. Opening is the full included angle in degrees.

    Pass total and inner-face normal reactions for each jaw in N. Slide is
    this step's force-weighted mean relative tangential travel in mm.
    """
    step: int
    jaw_n: tuple[float, float]
    inner_n: tuple[float, float]
    opening_deg: float
    gap_mm: float
    slide_mm: float = 0.0


class ReplayGuard:
    """Check a close, pull, hold, release and withdrawal at 480 Hz.

    Use allow(k, phase, previous) before integrating proposal k. A refusal
    persists. Use finish(last) to consume the final solve exactly once.
    """

    hz = 480
    dwell = 24
    phases = ("close", "pull", "hold", "release", "withdraw")

    def __init__(self):
        self.accepted = 0
        self.phase = None
        self.reason = None
        self.finished = False
        self.preload = 0
        self.clearance = 0
        self._grasped = False
        self._opposition_lost = False
        self._released = False
        self._tail_jaw = None
        self._tail_length = 0
        self._travel = {"pull": 0.0, "hold": 0.0}
        self._retreat = 0.0

    def _block(self, reason):
        if self.reason is None:
            self.reason = reason
        return False

    def _observe(self, sample):
        if not isinstance(sample, Observation) or sample.step != self.accepted - 1:
            return self._block("Missing or out-of-order observation")
        jaw, inner = sample.jaw_n, sample.inner_n
        values = (*jaw, *inner, sample.opening_deg, sample.gap_mm, sample.slide_mm)
        if (len(jaw) != 2 or len(inner) != 2 or not all(map(isfinite, values))
                or min(*inner, sample.opening_deg, sample.slide_mm) < 0
                or any(i > j + 1e-8 or j < 0 for i, j in zip(inner, jaw))):
            return self._block("Invalid measurement")
        total, weak = sum(jaw), min(inner)
        if total > 1.0:
            return self._block("Total load exceeds 1 N")
        unloaded = total <= 1e-6
        self.clearance = self.clearance + 1 if unloaded and sample.gap_mm > 0 else 0
        if self.phase == "withdraw":
            return True if unloaded else self._block("Contact during withdrawal")
        if self.phase == "release":
            if weak > 1e-6:
                return True if not self._opposition_lost else self._block("Opposed contact returned")
            self._opposition_lost = True
            if unloaded:
                self._released = True
                return True
            side = int(jaw[1] > jaw[0])
            if (self._released or total > 0.025 or min(jaw) > 1e-6
                    or self._tail_jaw not in (None, side) or self._tail_length >= 120):
                return self._block("Invalid residual contact during release")
            self._tail_jaw, self._tail_length = side, self._tail_length + 1
            return True

        if self.phase == "close":
            qualified = weak >= 0.06 and total >= 0.16 and sample.opening_deg <= 10
            self.preload = self.preload + 1 if qualified else 0
            self._grasped |= self.preload >= self.dwell
        if self._grasped and weak < 0.04:
            return self._block("Loss of grip before release")
        if self.phase in self._travel:
            self._travel[self.phase] += sample.slide_mm
            limit = 0.60 if self.phase == "pull" else 0.12
            if self._travel[self.phase] > limit:
                return self._block(f"Excessive sliding during {self.phase}")
        return True

    def allow(self, k: int, phase: str, previous: Observation | None = None, *, retreat_mm=0.0):
        """Check the proposed phase and signed axial retreat for this interval."""
        if self.reason or self.finished:
            return False
        if k != self.accepted or phase not in self.phases or not isfinite(retreat_mm):
            return self._block("Invalid proposal")
        if k == 0:
            if previous is not None or phase != "close":
                return self._block("Begin with closure and no prior observation")
        elif not self._observe(previous):
            return False
        elif self.phases.index(phase) - self.phases.index(self.phase) not in (0, 1):
            return self._block("Invalid phase transition")
        if phase != self.phase:
            self._retreat = 0.0
        self._retreat += retreat_mm
        speed = self.hz * retreat_mm
        if phase == "close" and (speed > 1.0 or self._retreat > 0.5):
            return self._block("Retreat before loading")
        if phase == "pull" and self.preload < self.dwell:
            return self._block("Insufficient consecutive preload")
        if phase == "release" and self.clearance < self.dwell and (speed >= 8 or self._retreat >= 0.5):
            return self._block("Retreat before separation")
        if phase == "withdraw" and (not self._released or self.clearance < self.dwell):
            return self._block("Insufficient consecutive clearance")
        self.phase = phase
        self.accepted += 1
        return True

    def finish(self, last: Observation):
        """Verify the last result without authorizing an extra solver step."""
        if self.reason or self.finished:
            return False
        if self.phase != "withdraw":
            return self._block("Incomplete grasp")
        if not self._observe(last):
            return False
        if self.clearance < self.dwell:
            return self._block("Incomplete separation")
        self.finished = True
        return True
