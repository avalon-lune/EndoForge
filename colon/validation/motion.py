# SPDX-License-Identifier: Apache-2.0
"""Finite-strain motion measurements on a fixed triangle mesh, in millimeters.

The per-face displacement is relative to a rigid fit of the reference ring.
The mask tests intrinsic change as well as motion. Use shared vertex IDs at
UV seams. Spatially adjacent but detached faces must keep separate indices.
"""

from dataclasses import dataclass

import numpy as np


def _points(data, shape=None):
    a = np.asarray(data, dtype=float)
    if a.ndim != 2 or a.shape[1] != 3 or not np.isfinite(a).all():
        raise ValueError("Expected finite 3D coordinates")
    if shape is not None and a.shape != shape:
        raise ValueError("Point correspondence changed")
    return a


def _triangles(faces, count):
    f = np.asarray(faces)
    if (f.ndim != 2 or f.shape[1] != 3 or not len(f) or f.dtype.kind not in "iu"
            or f.min() < 0 or f.max() >= count):
        raise ValueError("Expected nonempty triangle indices into the vertices")
    return f.astype(np.intp, copy=True)


def _areas(points, faces):
    e = points[faces[:, 1:]] - points[faces[:, :1]]
    normal = np.cross(e[:, 0], e[:, 1])
    magnitude = np.linalg.norm(normal, axis=1)
    if (magnitude <= 0).any() or not np.isfinite(magnitude).all():
        raise ValueError("Collapsed or invalid triangle")
    return magnitude / 2, normal / magnitude[:, None]


def fit_rigid(before, after, weights):
    """Return Q, t minimizing sum w[i] |before[i] @ Q + t - after[i]|^2."""
    x = _points(before)
    y = _points(after, x.shape)
    w = np.asarray(weights, dtype=float)
    if (w.shape != (len(x),) or not np.isfinite(w).all() or
            np.any(w < 0) or w.sum() <= 0):
        raise ValueError("Weights must be nonnegative with positive sum")
    w = w / w.sum()
    a, b = w @ x, w @ y
    left, spectrum, right = np.linalg.svd((x - a).T @ ((y - b) * w[:, None]))
    if spectrum[1] <= spectrum[0] * 1e-12:
        raise ValueError("The rigid fit needs non-collinear support")
    flip = 1.0 if np.linalg.det(left @ right) > 0 else -1.0
    rotation = (left * [1.0, 1.0, flip]) @ right
    return rotation, b - a @ rotation


def shape_residual(before, after, faces):
    """Area-lumped vertex RMS after removing a proper rotation and translation."""
    x = _points(before)
    y = _points(after, x.shape)
    f = _triangles(faces, len(x))
    area, _ = _areas(x, f)
    w = np.bincount(f.ravel(), weights=np.repeat(area / 3, 3), minlength=len(x))
    q, t = fit_rigid(x, y, w)
    return float(np.sqrt(np.average(np.sum((y - x @ q - t) ** 2, axis=1), weights=w)))


def _pairs(faces):
    # Group the three directed edges of each face by the two endpoint IDs.
    n = len(faces)
    edges = np.concatenate([faces[:, [a, (a + 1) % 3]] for a in range(3)])
    keys = np.sort(edges, axis=1)
    order = np.lexsort((keys[:, 1], keys[:, 0]))
    same = np.all(np.diff(keys[order], axis=0) == 0, axis=1)
    if (same[1:] & same[:-1]).any():
        raise ValueError("Non-manifold edge")
    a, b = order[:-1][same], order[1:][same]
    if np.any(edges[a, 0] == edges[b, 0]):
        raise ValueError("Adjacent triangles need consistent winding")
    return a % n, b % n, edges[a]


@dataclass(frozen=True)
class Measurement:
    p90_mm: float
    connected_area_mm2: float
    included: np.ndarray
    displacement_mm: np.ndarray
    strain: np.ndarray
    bending_rad: np.ndarray


class WallStudy:
    """Fixed rest areas and fixed material masks for a matched pair of pulls."""

    def __init__(self, rest, faces, site_mm, *, target_face=None):
        self.rest = _points(rest).copy()
        self.faces = _triangles(faces, len(self.rest))
        site = np.asarray(site_mm, dtype=float)
        if site.shape != (3,) or not np.isfinite(site).all():
            raise ValueError("Use one finite 3D contact site")
        self.area, _ = _areas(self.rest, self.faces)
        self.i, self.j, self.edges = _pairs(self.faces)
        self.radius = np.linalg.norm(self.rest[self.faces].mean(axis=1) - site, axis=1)
        # The photographed wall was a separate mesh in the original study.
        # When the caller supplies several layers, discard unrelated components
        # before fitting the ring or computing a displacement percentile.
        if target_face is None:
            target_face = int(np.argmin(self.radius))
        if not isinstance(target_face, (int, np.integer)) or not 0 <= target_face < len(self.faces):
            raise ValueError("Expected a valid target face index")
        if self.radius[target_face] >= 2:
            raise ValueError("The target face must lie in the 2 mm seed")
        labels = self._labels(np.ones(len(self.faces), dtype=bool))
        self.target = labels == labels[target_face]
        self.radius[~self.target] = np.inf
        self.ring = (self.radius >= 13) & (self.radius < 25)
        if self.radius.min() >= 2 or self.ring.sum() < 3:
            raise ValueError("Mesh must cover both the seed and the reference ring")

    def _geometry(self, points):
        x = _points(points, self.rest.shape)
        _, normal = _areas(x, self.faces)
        axis = x[self.edges[:, 1]] - x[self.edges[:, 0]]
        axis = axis / np.linalg.norm(axis, axis=1)[:, None]
        p, q = normal[self.i], normal[self.j]
        angles = np.arctan2((np.cross(p, q) * axis).sum(1), (p * q).sum(1))
        tri = x[self.faces]
        edges = tri[:, 1:] - tri[:, :1]
        return tri.mean(axis=1), edges @ edges.transpose(0, 2, 1), angles

    def _neighborhood_sum(self, field):
        total = field.copy()
        np.add.at(total, self.i, field[self.j])
        np.add.at(total, self.j, field[self.i])
        return total

    def _labels(self, valid):
        # Components must share a complete edge, never only a corner.
        labels = np.arange(len(self.faces))
        keep = valid[self.i] & valid[self.j]
        a, b = self.i[keep], self.j[keep]
        while True:
            roots = labels.copy()
            np.minimum.at(labels, a, roots[b])
            np.minimum.at(labels, b, roots[a])
            labels = labels[labels]
            if np.array_equal(roots, labels):
                break
        return labels

    def _connected(self, valid):
        labels = self._labels(valid)
        seed = valid & (self.radius < 2)
        if not seed.any():
            return np.zeros_like(valid)
        area = np.bincount(labels[seed], weights=self.area[seed])
        return valid & (labels == np.argmax(area))

    def measure(self, before, after, threshold_mm):
        """Evaluate one frame. Keep threshold fixed across both trajectories."""
        if not np.isfinite(threshold_mm) or threshold_mm < 0:
            raise ValueError("Invalid displacement threshold")
        x, g, theta = self._geometry(before)
        y, h, phi = self._geometry(after)
        q, t = fit_rigid(x[self.ring], y[self.ring], self.area[self.ring])
        d = np.linalg.norm(y - x @ q - t, axis=1)
        # If G = L L^T, the eigenvalues of inv(L) H inv(L)^T are squared
        # principal stretches, including for curved and oblique elements.
        basis = np.linalg.inv(np.linalg.cholesky(g))
        stretch2 = np.linalg.eigvalsh(basis @ h @ basis.transpose(0, 2, 1))
        if np.any(stretch2 <= 0):
            raise ValueError("Ill-conditioned surface metric")
        raw = np.max(np.abs(np.sqrt(stretch2) - 1), axis=1)
        strain = self._neighborhood_sum(self.area * raw) / self._neighborhood_sum(self.area)
        angle = np.abs(np.arctan2(np.sin(phi - theta), np.cos(phi - theta)))
        bending = np.zeros_like(strain)
        np.maximum.at(bending, self.i, angle)
        np.maximum.at(bending, self.j, angle)
        active = (strain >= 0.05) | (bending >= np.deg2rad(2))
        mask = self._connected(active & (d >= threshold_mm) & (self.radius < 13))
        core = np.flatnonzero(self.radius < 5)
        ranked = core[np.argsort(d[core])]
        mass = self.area[ranked].cumsum()
        p90 = d[ranked[np.searchsorted(mass, 0.9 * mass[-1])]]
        return Measurement(float(p90), float(self.area[mask].sum()), mask, d, strain, bending)
