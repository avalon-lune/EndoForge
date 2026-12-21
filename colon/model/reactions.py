# SPDX-License-Identifier: Apache-2.0
"""Time averaging and the host-patch force split of Leaf70/attachment.py."""

from dataclasses import dataclass
import numpy as np

from .section import points


def interval_means(forces_N, source_edges_s, target_edges_s):
    """Rebin interval means at a different rate with the same total impulse."""
    source = np.asarray(source_edges_s, dtype=float)
    target = np.asarray(target_edges_s, dtype=float)
    for t in (source, target):
        if (t.ndim != 1 or len(t) < 2 or not np.isfinite(t).all()
                or np.any(np.diff(t) <= 0)):
            raise ValueError("Expected strictly increasing finite interval boundaries")
    if not np.allclose(source[[0, -1]], target[[0, -1]], rtol=0, atol=1e-12):
        raise ValueError("Source and target must cover the same time span")
    forces = np.asarray(forces_N, dtype=float)
    if forces.ndim < 1 or len(forces) != len(source) - 1 or not np.isfinite(forces).all():
        raise ValueError("Expected one finite force field per source interval")
    # Integrate the piecewise-constant signal once, then sample its primitive.
    dims = (slice(None),) + (None,) * (forces.ndim - 1)
    impulse = np.zeros((len(source), *forces.shape[1:]))
    impulse[1:] = np.cumsum(forces * np.diff(source)[dims], axis=0)
    bins = np.clip(np.searchsorted(source, target) - 1, 0, len(forces) - 1)
    integral = impulse[bins] + (target - source[bins])[dims] * forces[bins]
    return np.diff(integral, axis=0) / np.diff(target)[dims]


@dataclass(frozen=True)
class WallLoads:
    mapped_N: np.ndarray
    carrier_N: np.ndarray
    local_N: np.ndarray


def return_loads(wall_mm, area_mm2, indices, weights, reactions_N, *, preload_N=None):
    """Map forces to wall nodes and retain separate rigid and differential loads.

    Each row of indices/weights describes the wall interpolation at one
    attachment. Positive reactions act on the wall. Supply the opposite of
    any prescribed support force acting on the attached sheet.
    """
    wall = points(wall_mm)
    area = np.asarray(area_mm2, dtype=float)
    if area.shape != (len(wall),) or not np.isfinite(area).all() or np.any(area <= 0):
        raise ValueError("Expected a positive area for each wall node")
    ids = np.asarray(indices)
    w = np.asarray(weights, dtype=float)
    if (ids.ndim != 2 or not ids.size or ids.dtype.kind not in "iu" or ids.min() < 0
            or ids.max() >= len(wall) or w.shape != ids.shape or not np.isfinite(w).all()
            or not np.allclose(w.sum(axis=1), 1, rtol=0, atol=1e-10)):
        raise ValueError("Expected valid wall indices and unit-sum weight rows")
    incremental = points(reactions_N, len(ids))
    if preload_N is not None:
        incremental = incremental - points(preload_N, len(ids))

    # Adjoint scatter preserves discrete virtual work before the split.
    mapped = np.zeros_like(wall)
    np.add.at(mapped, ids, w[:, :, None] * incremental[:, None, :])
    mass = area / area.sum()
    offset = wall - mass @ wall
    second = (offset.T * mass) @ offset
    inertia = np.trace(second) * np.eye(3) - second
    if np.linalg.matrix_rank(inertia) != 3:
        raise ValueError("A wall patch must contain at least three noncollinear points")
    torque = np.cross(offset, mapped).sum(axis=0)
    spin = np.linalg.solve(inertia, torque)
    rigid = mass[:, None] * (mapped.sum(axis=0) + np.cross(spin, offset))
    return WallLoads(mapped, rigid, mapped - rigid)
