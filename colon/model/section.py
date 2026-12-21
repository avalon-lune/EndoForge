# SPDX-License-Identifier: Apache-2.0
"""Measure the two faces of a paired sheet on an arbitrary triangle mesh.

Based on EndoForge Mechanics/Leaf70/thickness.py. Lengths are millimetres.
Both faces and the midsurface use the same material vertex indices.
"""

from dataclasses import dataclass
import numpy as np


def points(values, count=None):
    """Require finite Cartesian rows. The result may share memory with the input."""
    x = np.asarray(values, dtype=float)
    if (x.ndim != 2 or x.shape[1] != 3 or not len(x) or not np.isfinite(x).all()
            or (count is not None and len(x) != count)):
        raise ValueError("Expected one finite 3-vector per site")
    return x


def dot(a, b):
    return np.sum(a * b, axis=-1)


def unit(v):
    length = np.linalg.norm(v, axis=-1, keepdims=True)
    if np.any(length <= 1e-12) or not np.isfinite(length).all():
        raise ValueError("Undefined direction or degenerate surface")
    return v / length


def topology(triangles, count):
    """Validate winding and build ordered (end, end, left, right) hinges."""
    f = np.asarray(triangles)
    if (f.ndim != 2 or f.shape[1] != 3 or not len(f) or f.dtype.kind not in "iu"
            or f.max() >= count or f.min() < 0):
        raise ValueError("Expected a nonempty array of valid triangle indices")
    f = f.astype(np.intp)
    if np.any(f == np.roll(f, 1, axis=1)):
        raise ValueError("Triangle contains a repeated vertex")
    sides = np.concatenate([np.roll(f, i, axis=1) for i in range(3)])
    keys = np.sort(sides[:, :2], axis=1)
    order = np.lexsort((keys[:, 1], keys[:, 0]))
    keys, sides = keys[order], sides[order]
    matched = np.all(keys[1:] == keys[:-1], axis=1)
    if np.any(matched[1:] & matched[:-1]):
        raise ValueError("More than two triangles meet along one edge")
    left, right = sides[:-1][matched], sides[1:][matched]
    if np.any(left[:, 0] == right[:, 0]) or np.any(left[:, 2] == right[:, 2]):
        raise ValueError("Inconsistent winding or duplicate triangles")
    hinges = np.column_stack((left, right[:, 2]))
    return f, keys[np.r_[True, ~matched]], hinges


def lump(faces, face_amount, count):
    """Split each integrated face quantity equally among its three vertices."""
    return np.bincount(faces.ravel(), np.repeat(face_amount / 3, 3), minlength=count)


def _orient_pairs(faces, edges, area, projection):
    """Choose the upper side independently on each connected material sheet."""
    # Join vertex sets across undirected edges and shorten parent chains.
    parent = np.arange(len(area))
    while True:
        a, b = parent[edges].T
        if np.array_equal(a, b):
            break
        np.minimum.at(parent, np.maximum(a, b), np.minimum(a, b))
        parent = parent[parent]
    signed_volume = np.bincount(parent, weights=area * projection)
    flip = signed_volume[parent] < 0
    aligned = np.where(flip, -projection, projection)
    if np.any(aligned < -1e-12):
        raise ValueError("Upper and lower material pairs cross within one sheet")
    reverse = flip[faces[:, 0]]
    faces[reverse] = faces[reverse, ::-1]
    return faces


def surface_metrics(x, faces):
    """Face areas, lumped vertex areas and area-weighted vertex normals."""
    i, j, k = faces.T
    oriented = np.cross(x[j] - x[i], x[k] - x[i])
    areas = 0.5 * np.linalg.norm(oriented, axis=1)
    if np.any(areas <= 1e-12):
        raise ValueError("Collapsed triangle")
    normals = np.zeros_like(x, dtype=float)
    for vertices in faces.T:
        np.add.at(normals, vertices, oriented)
    return areas, lump(faces, areas, len(x)), unit(normals)


@dataclass(frozen=True)
class Section:
    mid_mm: np.ndarray
    faces: np.ndarray
    hinges: np.ndarray
    normal: np.ndarray
    area_mm2: np.ndarray
    thickness_mm: np.ndarray
    face_volume_mm3: np.ndarray
    volume_mm3: np.ndarray

    def mass_kg(self, density_kg_m3):
        """Lumped vertex masses. Each cubic millimetre is 1e-9 cubic metres."""
        if not np.isfinite(density_kg_m3) or density_kg_m3 <= 0:
            raise ValueError("Density must be finite and positive")
        return self.volume_mm3 * (density_kg_m3 * 1e-9)


def paired_section(upper_mm, lower_mm, triangles, *, minimum_mm=0.06):
    """Integrate linearly interpolated thickness over the reference midsurface."""
    if not np.isfinite(minimum_mm) or minimum_mm <= 0:
        raise ValueError("The thickness floor must be finite and positive")
    upper = points(upper_mm)
    lower = points(lower_mm, len(upper))
    mid = (upper + lower) * 0.5
    faces, edges, hinges = topology(triangles, len(mid))
    area, node_area, normal = surface_metrics(mid, faces)
    projection = dot(upper - lower, normal)
    if np.any(projection < -1e-12):
        oriented = _orient_pairs(faces, edges, node_area, projection)
        faces, _, hinges = topology(oriented, len(mid))
        area, node_area, normal = surface_metrics(mid, faces)
        projection = dot(upper - lower, normal)
    # Director shear lies in the tangent plane and contributes no extra mass.
    thickness = np.maximum(minimum_mm, np.abs(projection))
    volume = area * thickness[faces].mean(axis=1)
    return Section(mid, faces, hinges, normal, node_area, thickness, volume,
                   lump(faces, volume, len(mid)))
