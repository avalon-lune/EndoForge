# SPDX-License-Identifier: Apache-2.0
"""A quasistatic, displacement-controlled sheet for small independent experiments.

The finite-strain, transverse and bending terms follow the elastic quantities
in EndoForge Mechanics/V50/shell50.cpp. This solver minimizes a reduced
potential directly. It has no time history, collision model or thickness DOFs.
"""

from dataclasses import dataclass
import numpy as np

from .fibers import Fibers
from .section import Section, dot, lump, points, surface_metrics, unit


def _hinge(x, hinges):
    """Signed dihedral angle and its gradient with respect to four positions."""
    a, b, c, d = x[hinges].transpose(1, 0, 2)
    edge = b - a
    length = np.linalg.norm(edge, axis=1)
    axis = unit(edge)
    left, right = np.cross(axis, c - a), np.cross(d - a, axis)
    height = np.linalg.norm(left, axis=1) + np.linalg.norm(right, axis=1)
    first, second = unit(left), unit(right)
    angle = np.arctan2(dot(axis, np.cross(first, second)), dot(first, second))
    gc = -left / dot(left, left)[:, None]
    gd = -right / dot(right, right)[:, None]
    s = dot(c - a, axis) / length
    t = dot(d - a, axis) / length
    gb = -s[:, None] * gc - t[:, None] * gd
    gradients = np.stack((-(gb + gc + gd), gb, gc, gd), axis=1)
    return angle, gradients, 3 * length / height


@dataclass(frozen=True)
class ShellResponse:
    matrix_mJ: float
    bending_mJ: float
    fibers_mJ: np.ndarray
    force_N: np.ndarray
    thickness_ratio: np.ndarray  # one value per face

    @property
    def energy_mJ(self):
        return float(self.matrix_mJ + self.bending_mJ + self.fibers_mJ.sum())


@dataclass(frozen=True)
class Equilibrium:
    xyz_mm: np.ndarray
    support_N: np.ndarray  # force on the sheet, zero at free vertices
    free_residual_N: float
    iterations: int
    response: ShellResponse


class Shell:
    """Elastic midsurface with plane stress, hinge bending and two fiber families."""

    def __init__(self, section: Section, axial, *, modulus_kPa=5.0, poisson=0.42,
                 bend_scale=0.32, bulk_scale=3.0, fiber_scale=1.0, slack=0.0):
        if (not np.isfinite([modulus_kPa, poisson, bend_scale, bulk_scale]).all()
                or modulus_kPa <= 0 or not 0 <= poisson < 0.5
                or bend_scale < 0 or bulk_scale < 0):
            raise ValueError("Invalid elastic moduli")
        self.section = section
        self.fibers = Fibers(section, axial, modulus_kPa=modulus_kPa,
                             scale=fiber_scale, slack=slack)
        young = 1e-3 * modulus_kPa  # kPa to N/mm²
        self.shear = young / (2 * (1 + poisson))
        self.bulk = 2 * self.shear * bulk_scale * poisson / (1 - 2 * poisson)

        x, f = section.mid_mm, section.faces
        rest_edges = x[f[:, 1:]] - x[f[:, :1]]
        u = unit(rest_edges[:, 0])
        v = unit(np.cross(np.cross(u, rest_edges[:, 1]), u))
        local_edges = rest_edges @ np.stack((u, v), axis=2)
        self.inverse = np.linalg.inv(local_edges)
        self.angle, _, factor = _hinge(x, section.hinges)
        h = section.thickness_mm[section.hinges].mean(axis=1)
        self.rigidity = factor * bend_scale * young * h**3 / (12 * (1 - poisson**2))

    def evaluate(self, xyz_mm):
        """Evaluate energy in mJ and internal forces in N. Each force is -dE/dx."""
        ref = self.section
        x = points(xyz_mm, len(ref.mid_mm))
        f = ref.faces
        edges = x[f[:, 1:]] - x[f[:, :1]]
        a, b = (self.inverse @ edges).transpose(1, 0, 2)
        oriented = np.cross(a, b)
        j = np.linalg.norm(oriented, axis=1)
        n = unit(oriented)

        # dJ/da and dJ/db also give an explicit polar factor for a 3x2 map.
        da, db = np.cross(b, n), np.cross(n, a)
        trace = np.sqrt(dot(a, a) + dot(b, b) + 2 * j)[:, None]
        ua = a - (a + da) / trace
        ub = b - (b + db) / trace
        mu, bulk = self.shear, self.bulk
        # The transverse stretch minimizes mu*(q-1)^2 + bulk/2*(J*q-1)^2.
        # At that minimum its derivative drops out of the in-plane variation.
        q = (2 * mu + bulk * j) / (2 * mu + bulk * j**2)
        dilatation = j * q - 1
        density = mu * (dot(ua, ua) + dot(ub, ub) + (q - 1)**2) + bulk * dilatation**2 / 2
        volume = ref.face_volume_mm3
        pressure = (bulk * dilatation * q)[:, None]
        stress = np.stack((2 * mu * ua + pressure * da, 2 * mu * ub + pressure * db), axis=1)
        end_force = -volume[:, None, None] * (self.inverse.transpose(0, 2, 1) @ stress)
        response = self.fibers.evaluate(x)
        force = response.force_N.copy()
        np.add.at(force, f[:, 1:], end_force)
        np.add.at(force, f[:, 0], -end_force.sum(axis=1))
        angle, grad, _ = _hinge(x, ref.hinges)
        change = (angle - self.angle + np.pi) % (2 * np.pi) - np.pi
        moment = self.rigidity * change
        np.add.at(force, ref.hinges, -moment[:, None, None] * grad)
        return ShellResponse(float(volume @ density), float(0.5 * moment @ change),
                             response.energy_mJ, force, q)

    def skins(self, xyz_mm, thickness_ratio):
        """Offset the posed midsurface using area-averaged transverse stretches."""
        ref = self.section
        x = points(xyz_mm, len(ref.mid_mm))
        q = np.asarray(thickness_ratio, dtype=float)
        if q.shape != (len(ref.faces),) or not np.isfinite(q).all() or np.any(q <= 0):
            raise ValueError("Expected a positive thickness ratio for every face")
        _, _, normal = surface_metrics(x, ref.faces)
        area = ref.face_volume_mm3 / ref.thickness_mm[ref.faces].mean(axis=1)
        stretch = lump(ref.faces, q * area, len(x)) / ref.area_mm2
        offset = (0.5 * ref.thickness_mm * stretch)[:, None] * normal
        return x + offset, x - offset

    def solve(self, initial_mm, fixed, *, external_N=None, tolerance_N=1e-7,
              max_iterations=500):
        """Minimize total potential with the marked sites fixed at initial_mm.

        A limited-memory BFGS search works only in the free coordinates.
        Convergence means every free node meets the requested force tolerance.
        """
        x = points(initial_mm, len(self.section.mid_mm)).copy()
        fixed = np.asarray(fixed)
        if (fixed.shape != (len(x),) or fixed.dtype.kind != "b" or not fixed.any()
                or not np.isfinite(tolerance_N) or tolerance_N <= 0 or max_iterations < 1):
            raise ValueError("Expected a nonempty support mask and positive solver limits")
        load = np.zeros_like(x) if external_N is None else points(external_N, len(x))
        free = ~fixed
        history = []
        response = self.evaluate(x)
        for iteration in range(max_iterations + 1):
            total = response.force_N + load
            grad = -total[free]
            error = float(np.linalg.norm(grad, axis=1).max(initial=0.0))
            if error <= tolerance_N:
                support = np.zeros_like(x)
                support[fixed] = -total[fixed]
                return Equilibrium(x, support, error, iteration, response)
            if iteration == max_iterations:
                break

            # Two-loop recursion for the search direction using recent
            # displacement and gradient differences in the free subspace.
            direction = -grad.copy()
            coefficients = []
            for step, jump, curvature in reversed(history):
                alpha = np.sum(step * direction) / curvature
                direction -= alpha * jump
                coefficients.append(alpha)
            if history:
                _, last_jump, last_curvature = history[-1]
                direction *= last_curvature / np.sum(last_jump**2)
            else:
                direction *= 1 / (self.shear * self.section.thickness_mm.mean())
            for (step, jump, curvature), alpha in zip(history, reversed(coefficients)):
                direction += step * (alpha - np.sum(jump * direction) / curvature)

            # Backtrack on stored energy minus external work.
            descent = np.sum(grad * direction)
            for cut in range(32):
                trial = x.copy()
                step = direction * (0.5**cut)
                trial[free] += step
                try:
                    candidate = self.evaluate(trial)
                except ValueError:  # a collapsed trial is inadmissible
                    continue
                delta = candidate.energy_mJ - response.energy_mJ - np.sum(load[free] * step)
                if delta <= 1e-4 * (0.5**cut) * descent:
                    break
            else:
                raise RuntimeError("No decreasing step found for the shell potential")

            jump = (response.force_N - candidate.force_N)[free]
            curvature = np.sum(step * jump)
            if curvature > 1e-20:
                history.append((step, jump, curvature))
                history = history[-10:]
            x, response = trial, candidate
        raise RuntimeError(f"Unresolved free-node force {error:.6g} N after {max_iterations} iterations")
