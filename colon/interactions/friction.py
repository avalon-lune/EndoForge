# SPDX-License-Identifier: Apache-2.0
"""Material-point friction under a prescribed normal reaction and relative step."""

from dataclasses import dataclass

import numpy as np


@dataclass(frozen=True)
class JawContact:
    """Motion is tissue displacement minus jaw displacement in world axes."""
    sample: int
    jaw: int
    normal: tuple[float, float, float]
    force_n: float
    motion_mm: tuple[float, float, float]


@dataclass(frozen=True)
class FrictionStep:
    """Output vectors follow input order. Work and loss include both jaws."""
    force_n: np.ndarray
    elastic_mm: np.ndarray
    slip_mm: np.ndarray
    stored_nmm: float
    work_nmm: float
    loss_nmm: float


class JawHistory:
    """One tangential spring for each (material sample, jaw) pair.

    Call step once per physical interval with all active contacts. An empty
    interval or a skipped index interrupts contact. Released elastic energy
    contributes to the loss for that interval.
    """

    def __init__(self, *, mu=0.965, compliance_mm_n=0.0056):
        if not np.isfinite([mu, compliance_mm_n]).all() or mu < 0 or compliance_mm_n <= 0:
            raise ValueError("Invalid friction or tangential compliance")
        self.mu = mu
        self.compliance = compliance_mm_n
        self._previous = {}
        self._last_step = None
        self._stored = 0.0

    def step(self, index: int, contacts: list[JawContact]) -> FrictionStep:
        if not isinstance(index, (int, np.integer)) or index < 0:
            raise ValueError("Expected a nonnegative integer index")
        if self._last_step is not None and index <= self._last_step:
            raise ValueError("Advance all samples together in increasing step order")
        old = self._previous if self._last_step == index - 1 else {}
        keys = [(c.sample, c.jaw) for c in contacts]
        if len(set(keys)) != len(keys) or any(s < 0 or j not in (0, 1) for s, j in keys):
            raise ValueError("Expected unique (sample, jaw) pairs with jaw 0 or 1")
        shape = (len(keys), 3)
        normal = np.array([c.normal for c in contacts], float).reshape(shape)
        motion = np.array([c.motion_mm for c in contacts], float).reshape(shape)
        load = np.array([c.force_n for c in contacts], float)
        length = np.linalg.norm(normal, axis=1, keepdims=True)
        if (not all(np.isfinite(a).all() for a in (normal, motion, load))
                or np.any(length < 1e-12) or np.any(load < 0)):
            raise ValueError("Invalid contact normal, displacement or normal force")
        normal /= length
        tangent = np.eye(3) - normal[:, :, None] * normal[:, None, :]
        prior = np.array([old.get(key, (0, 0, 0)) for key in keys], float).reshape(shape)
        trial = np.einsum("nij,nj->ni", tangent, prior + motion)
        active = load > 1e-9
        trial[~active] = 0
        # Project the trial extension onto the Coulomb disk in displacement
        # space. The part outside this disk is irreversible sliding.
        bound = (self.mu * self.compliance) * load
        radius = np.linalg.norm(trial, axis=1)
        scale = np.divide(bound, radius, out=np.ones_like(radius), where=radius > bound)
        elastic = trial * scale[:, None]
        force = -elastic / self.compliance
        work = -float(np.sum(force * motion))
        stored = float(np.sum(elastic**2)) / (2 * self.compliance)
        loss = work + self._stored - stored
        self._previous = {keys[i]: elastic[i].copy() for i in np.flatnonzero(active)}
        self._last_step, self._stored = index, stored
        return FrictionStep(force, elastic, trial - elastic, stored, work, loss)
