# SPDX-License-Identifier: Apache-2.0
"""Two material histories with different loading and unloading laws."""

from dataclasses import dataclass

import numpy as np


def _positive(*values):
    if not np.isfinite(values).all() or np.min(values) <= 0:
        raise ValueError("Expected finite positive parameters")


@dataclass(frozen=True)
class AttachmentStep:
    """Force is the load on the spring. Its reaction on the seat is opposite."""
    force_n: np.ndarray
    energy_nmm: float
    work_nmm: float
    loss_nmm: float


class MaxwellAttachment:
    """A 3D spring and dashpot in series, recruited without prestretch.

    The first recruited step defines the unloaded seat. Recruitment persists
    until a new attachment is constructed. Time is in seconds.
    """

    def __init__(self, stiffness_n_mm, relaxation_s):
        _positive(stiffness_n_mm, relaxation_s)
        self.k = stiffness_n_mm
        self.tau = relaxation_s
        self._seat = None
        self._extension = np.zeros(3)

    def effective_stiffness(self, dt_s):
        """Backward Euler tangent after eliminating the massless junction."""
        _positive(dt_s)
        return self.k / (1 + dt_s / self.tau)

    def condensed_mobility(self, mobility, seat_map, dt_s):
        """Apply a recruited attachment to a symmetric, positive mobility A.

        The (3, n) seat map H transforms generalized motion into relative
        seat displacement. The Woodbury identity reduces the update to a
        three-dimensional solve even when the carrier has many modes.
        """
        a = np.asarray(mobility, float)
        h = np.asarray(seat_map, float)
        if (a.ndim != 2 or a.shape[0] != a.shape[1] or h.shape != (3, a.shape[0])
                or not np.isfinite(a).all() or not np.isfinite(h).all() or not np.allclose(a, a.T)):
            raise ValueError("Expected a symmetric (n, n) mobility and a (3, n) seat map")
        coupling = h @ a
        local = coupling @ h.T + np.eye(3) / self.effective_stiffness(dt_s)
        return a - coupling.T @ np.linalg.solve(local, coupling)

    def step(self, seat_mm, dt_s, *, recruit=True):
        """Commit one displacement after solving the motion of the seat."""
        y = np.asarray(seat_mm, float)
        if y.shape != (3,) or not np.isfinite(y).all():
            raise ValueError("Seat must be a finite displacement vector of length three")
        tangent = self.effective_stiffness(dt_s)
        if self._seat is None:
            if recruit:
                self._seat = y.copy()
            return AttachmentStep(np.zeros(3), 0.0, 0.0, 0.0)
        increment = y - self._seat
        force = tangent * (self._extension + increment)
        stretch = force / self.k
        change = stretch - self._extension
        # The first term is viscous loss. The second is the discrete
        # backward Euler loss in the elastic element.
        loss = (dt_s / (self.k * self.tau)) * (force @ force) + 0.5*self.k * (change @ change)
        self._extension = stretch
        self._seat = y.copy()
        return AttachmentStep(force, 0.5 * (force @ stretch), force @ increment, loss)


class WallRecovery:
    """Two Kelvin creep branches driven by a dimensionless load in [0, 1].

    The loading rate varies with the difference between load and state.
    During complete unloading the two branches decay exponentially.
    """

    def __init__(self, thickness_ratio, *, recovery_s=(0.052, 0.31), mix=0.62, viscosity=1.0):
        thickness = np.atleast_1d(np.asarray(thickness_ratio, float))
        times = np.asarray(recovery_s, float)
        if thickness.ndim != 1 or not thickness.size or times.shape != (2,) or not 0 <= mix <= 1:
            raise ValueError("Expected site thickness ratios, two time constants and a unit mixing fraction")
        _positive(*thickness, *times, viscosity)
        self.tau_s = times[:, None] * viscosity * thickness[None, :] ** np.array([[0.65], [1.2]])
        self._state = np.zeros_like(self.tau_s)
        self._weights = np.array([mix, 1 - mix])

    @property
    def fast(self):
        return self._state[0].copy()

    @property
    def slow(self):
        return self._state[1].copy()

    def step(self, level, dt_s):
        """Update using the loading rate frozen at the beginning of this step."""
        _positive(dt_s)
        drive = np.broadcast_to(np.asarray(level, float), self._state.shape[1:])
        if not np.isfinite(drive).all() or np.any((drive < 0) | (drive > 1)):
            raise ValueError("Each drive must be between zero and one")
        difference = drive - self._state
        rate = (1 + 0.78 * difference.clip(min=0)) / self.tau_s
        self._state -= difference * np.expm1(-dt_s * rate)
        return self._weights @ self._state
