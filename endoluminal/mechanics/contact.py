# SPDX-License-Identifier: Apache-2.0
"""Normal loads on the two inclined pads of the endoluminal grasper.

World coordinates use metres. The contact law uses millimetres, newtons
and the area of the *unloaded* tissue. All point arrays have shape (n, 3).
"""

from math import cos, radians, sin
from typing import NamedTuple

import numpy as np


HALF_EXTENTS_MM = (0.08, 0.48, 0.68)
ROUNDING_MM = 0.31
INCLINATION_RAD = radians(11.0)
ACTIVATION_MM = 0.063
STIFFNESS_N_MM3 = 2.1
MIN_GAP_MM = 0.00015  # The simulation rejects steps below this gap.


class ContactField(NamedTuple):
    """One entry per supplied quadrature point in the original row order."""

    gap_mm: np.ndarray
    pressure_N_mm2: np.ndarray
    normal_load_N: np.ndarray


def _turn_y(angle_rad: float) -> np.ndarray:
    c, s = cos(angle_rad), sin(angle_rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])


def _pose(jaw_to_world) -> np.ndarray:
    transform = np.asarray(jaw_to_world, dtype=np.float64)
    if transform.shape != (4, 4) or not np.isfinite(transform).all():
        raise ValueError("Expected a finite 4 by 4 jaw-to-world transform")
    if not np.array_equal(transform[3], [0, 0, 0, 1]):
        raise ValueError("Invalid homogeneous row in jaw pose")
    rotation = transform[:3, :3]
    if (not np.allclose(rotation.T @ rotation, np.eye(3), rtol=0, atol=1e-10)
            or np.linalg.det(rotation) <= 0):
        raise ValueError("Jaw pose must contain a proper rotation")
    return transform


def check_opening(jaw_203, jaw_204, opening_rad: float) -> None:
    """Check the common hinge and the signed full opening under load."""
    plus, minus = _pose(jaw_203), _pose(jaw_204)
    if not np.allclose(plus[:3, 3], minus[:3, 3], rtol=0, atol=1e-12):
        raise ValueError("Jaw origins must describe the same hinge in metres")
    if not 0 <= opening_rad < np.pi:
        raise ValueError("Expected the full jaw opening in radians")
    relative = minus[:3, :3].T @ plus[:3, :3]
    if not np.allclose(relative, _turn_y(opening_rad), rtol=0, atol=1e-10):
        raise ValueError("Jaw IDs or poses disagree with the observed opening")


def _points(coordinates) -> np.ndarray:
    points = np.asarray(coordinates, dtype=np.float64)
    if points.ndim != 2 or points.shape[1] != 3 or not np.isfinite(points).all():
        raise ValueError("Expected a finite array of shape (n, 3)")
    return points


def rounded_gap_mm(pad_points_mm) -> np.ndarray:
    """Signed distance to the rounded pad surface, negative in the interior."""
    excess = np.abs(_points(pad_points_mm)) - HALF_EXTENTS_MM
    outside = np.linalg.norm(np.maximum(excess, 0.0), axis=1)
    inside = np.minimum(excess.max(axis=1), 0.0)
    return outside + inside - ROUNDING_MM


def pad_gap_mm(world_m, jaw_id: int, jaw_to_world) -> np.ndarray:
    """Evaluate a single jaw at world points. Pose translations are in metres."""
    if jaw_id not in (203, 204):
        raise ValueError("Expected jaw ID 203 or 204")
    side = 1 if jaw_id == 203 else -1
    pose = _pose(jaw_to_world)
    # Inverse of x_world = R x_jaw + t, applied to row vectors.
    jaw_mm = 1_000 * (_points(world_m) - pose[:3, 3]) @ pose[:3, :3]

    # The distal medial edge of the core is the same landmark in both frames.
    edge_jaw_mm = (side * 0.355, 0.0, 6.33)
    edge_pad_mm = (-side * HALF_EXTENTS_MM[0], 0.0, HALF_EXTENTS_MM[2])
    pad_to_jaw = _turn_y(-side * INCLINATION_RAD)
    pad_mm = (jaw_mm - edge_jaw_mm) @ pad_to_jaw + edge_pad_mm
    return rounded_gap_mm(pad_mm)


def pressure_N_mm2(gap_mm) -> np.ndarray:
    """Nominal pressure at valid gaps. Separated sites carry zero pressure."""
    gap = np.asarray(gap_mm, dtype=np.float64)
    if not np.isfinite(gap).all() or np.any(gap < MIN_GAP_MM):
        raise ValueError(f"Contact gaps must be finite and at least {MIN_GAP_MM} mm")
    return STIFFNESS_N_MM3 * ACTIVATION_MM * np.maximum(ACTIVATION_MM / gap - 1, 0)


def evaluate_contacts(world_m, unloaded_area_m2, jaw_id: int, jaw_to_world) -> ContactField:
    """Compute the geometric gap, nominal pressure and scalar normal load per site."""
    gap = pad_gap_mm(world_m, jaw_id, jaw_to_world)
    areas = np.asarray(unloaded_area_m2, dtype=np.float64)
    if areas.shape != gap.shape or not np.isfinite(areas).all() or np.any(areas <= 0):
        raise ValueError("Supply one finite positive unloaded area in m^2 per point")
    pressure = pressure_N_mm2(gap)
    return ContactField(gap, pressure, pressure * (areas * 1_000_000))
