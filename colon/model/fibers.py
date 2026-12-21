# SPDX-License-Identifier: Apache-2.0
"""Directional strain energy from the two families in Leaf70/attachment.py."""

from dataclasses import dataclass
import numpy as np

from .section import Section, points, unit


@dataclass(frozen=True)
class FiberResponse:
    energy_mJ: np.ndarray  # totals for the axial and transverse families
    force_N: np.ndarray   # integrated internal forces at the midsurface nodes
    stretch: np.ndarray   # per triangle, per family


def _potential(extension, toe):
    # Integral from zero of s^2 / (s + toe). Evaluate the small-extension
    # limit without subtracting the first two terms of log(1 + y).
    y = extension / toe
    series = y**3 * (1 / 3 - y / 4 + y**2 / 5 - y**3 / 6)
    return toe**2 * np.where(y < 1e-3, series, np.log1p(y) - y + y**2 / 2)


class Fibers:
    """Bind oriented rest directions once and reuse the same map on every pose."""

    def __init__(self, section: Section, axial, *, modulus_kPa, transverse=None,
                 slack=0.0, scale=1.0):
        values = np.array([modulus_kPa, slack, scale], float)
        if not np.isfinite(values).all() or np.any(values < 0):
            raise ValueError("Expected nonnegative finite fiber coefficients")
        x, f = section.mid_mm, section.faces
        self.count = len(x)
        self.faces = f
        d = unit(points(axial, self.count))
        v = np.cross(section.normal, d) if transverse is None else points(transverse, self.count)
        directions = np.stack([d, unit(v)], axis=2)[f].mean(axis=1)
        # Find two linear combinations of the reference edges. A unit material
        # line in either direction must have unit length in the reference pose.
        edges = (x[f[:, 1:]] - x[f[:, :1]]).transpose(0, 2, 1)
        coeff = np.linalg.pinv(edges) @ directions
        length = np.linalg.norm(edges @ coeff, axis=1, keepdims=True)
        if np.any(length < 1e-10):
            raise ValueError("Fiber directions cancel or have no in-plane component")
        self.coeff = coeff / length
        self.gain = (modulus_kPa * 1e-3 * scale * section.face_volume_mm3[:, None]
                     * np.array([0.34, 0.105]))
        self.onset = 1 + slack + np.array([0.053, 0.102])

    def evaluate(self, current_mm):
        """Return the potential and its negative gradient at the current pose."""
        x = points(current_mm, self.count)
        f = self.faces
        edges = x[f[:, 1:]] - x[f[:, :1]]
        lines = self.coeff.transpose(0, 2, 1) @ edges
        stretch = np.linalg.norm(lines, axis=2)
        extension = np.maximum(stretch - self.onset, 0.0)
        toe = 0.085
        energy = (self.gain * _potential(extension, toe)).sum(axis=0)
        tension = self.gain * extension**2 / (extension + toe)
        along = lines * (tension / np.maximum(stretch, 1e-12))[:, :, None]
        end_force = -(self.coeff @ along)
        force = np.zeros_like(x)
        np.add.at(force, f[:, 1:], end_force)
        np.add.at(force, f[:, 0], -end_force.sum(axis=1))
        return FiberResponse(energy, force, stretch)
