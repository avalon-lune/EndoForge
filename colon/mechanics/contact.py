# SPDX-License-Identifier: Apache-2.0
"""Fixed material samples on a periodic tetrahedral patch. Units are mm, s and N.

The Green tensor and quadratic transfer follow local_v40.py and local40.h.
The normal correction follows V60/coupled.py. The reduced normal solve assumes
a common contact direction and a fixed set of material coordinates.
"""

from dataclasses import dataclass
from itertools import permutations, product

import numpy as np


def material_frame(normal, axis):
    """Return orthonormal columns along, across and normal to a surface."""
    n, a = np.asarray(normal, float), np.asarray(axis, float)
    if n.shape != (3,) or a.shape != (3,) or not np.isfinite([n, a]).all():
        raise ValueError("Expected finite 3-vectors for normal and axis")
    if np.linalg.norm(n) < 1e-12:
        raise ValueError("A normal direction is required")
    n = n / np.linalg.norm(n)
    t = a - (a @ n) * n
    if np.linalg.norm(t) < 0.02:
        t = np.cross(n, np.eye(3)[np.argmin(abs(n))])
    t /= np.linalg.norm(t)
    return np.column_stack((t, np.cross(n, t), n))


def thickness_field(uvw_mm, heterogeneity=1.0):
    """Relative thickness at reference points in the local material frame."""
    u, v, _ = np.moveaxis(np.asarray(uvw_mm, float), -1, 0)
    rail = np.exp(-0.5 * ((v + 0.17*u + 2.4) / 2.35)**2)
    sulcus = np.exp(-0.5 * (((u + 0.35*v - 2.2) / 4.1)**2 + ((v - 1.75) / 3.0)**2))
    bed = np.tanh((u - 0.45*v - 2.0) / 7.6)
    return np.clip(1 + heterogeneity * (0.28*rail - 0.28*sulcus + 0.16*bed - 0.045), 0.55, 1.6)


def tetrahedral_kernel(cells, spacing_mm, *, young_kpa=5.0, poisson=0.4,
                       bend_mm=1.0, foundation_per_mm2=0.018, footprint_mm=1.0,
                       mirror=False):
    """Periodic displacement Green tensor in mm/N, indexed by lattice offset."""
    n, h = cells, spacing_mm
    if not isinstance(n, (int, np.integer)) or not 12 <= n <= 44:
        raise ValueError("Use 12 to 44 cells along each axis")
    params = [h, young_kpa, poisson, bend_mm, foundation_per_mm2, footprint_mm]
    if (not np.isfinite(params).all() or min(h, young_kpa, foundation_per_mm2) <= 0
            or min(bend_mm, footprint_mm) < 0 or not -1 < poisson < 0.5):
        raise ValueError("Invalid material or lattice parameters")
    young = young_kpa * 1e-3  # N/mm²
    mu = young / (2 * (1 + poisson))
    lam = 2 * mu * poisson / (1 - 2 * poisson)
    # Assemble each Fourier block directly. On a tetrahedron, each edge
    # of the three-edge path through a cube is aligned with a distinct
    # coordinate axis. Its complex difference quotient gives one component
    # of the constant gradient of the linear interpolant of a plane wave.
    k = 2 * np.pi * np.fft.fftfreq(n, d=h)
    directions = np.array([-1 if mirror else 1, 1, 1])
    phases = np.meshgrid(*(np.exp(1j * k * h * d) for d in directions),
                         indexing="ij", sparse=True)
    gram = np.zeros((n, n, n, 3, 3))
    gradient = np.empty((n, n, n, 3), dtype=complex)
    for path in permutations(range(3)):
        value = 1.0
        for dim in path:
            following = value * phases[dim]
            gradient[..., dim] = (following - value) / (h * directions[dim])
            value = following
        # The reflected path cancels the imaginary, skew part.
        gram += (gradient[..., :, None].conj() * gradient[..., None, :]).real / 6

    wave = np.trace(gram, axis1=-2, axis2=-1)
    isotropic = mu * (wave + foundation_per_mm2 + (bend_mm * wave)**2)
    stiffness = h**3 * ((lam + mu) * gram + isotropic[..., None, None] * np.eye(3))
    if np.linalg.eigvalsh(stiffness).min() <= 0:
        raise ArithmeticError("Indefinite periodic stiffness")
    inverse = np.linalg.inv(stiffness)
    # Each quadratic scatter/gather contributes variance h²/4. Supply the
    # missing variance in two equal, adjoint heat filters on fine lattices.
    variance = max(0.0, footprint_mm**2 - 0.25*h**2)
    if variance:
        k2 = k**2
        radial = k2[:, None, None] + k2[None, :, None] + k2[None, None, :]
        inverse *= np.exp(-variance * radial)[..., None, None]
    return np.fft.ifftn(inverse, axes=(0, 1, 2)).real


def normal_kernel(cells, spacing_mm, frame, thickness, compliance_mm_n=6.0):
    """Zero-mean wall correction. Thickness is a positive relative scale."""
    if not np.isfinite([thickness, compliance_mm_n]).all() or thickness <= 0 or compliance_mm_n < 0:
        raise ValueError("Invalid thickness or compliance")
    f = np.fft.fftfreq(cells) * cells * spacing_mm
    coords = np.stack(np.meshgrid(f, f, f, indexing="ij"), axis=-1)
    radius = np.sum(((coords @ frame) / [2.8, 2.0, 2.9])**2, axis=-1)
    shape = np.exp(-0.5*radius) - np.exp(-0.5*radius / 3.24) / 1.8**3
    spectrum = np.maximum(0.0, np.fft.fftn(shape).real)
    spectrum[0, 0, 0] = 0.0
    spatial = np.fft.ifftn(spectrum).real
    n = frame[:, 2]
    tensor = np.outer(n, n) + 0.065*np.eye(3)
    return (compliance_mm_n / thickness**1.45) * spatial[..., None, None] * tensor


def _binding(offsets_mm, cells, radius_mm):
    """Periodic node indices and the 27 weights of each tapered B-spline."""
    distance = np.linalg.norm(offsets_mm, axis=1)
    if np.any(distance >= radius_mm):
        raise ValueError("Every material sample must be inside the patch radius")
    t = np.minimum(1.0, (radius_mm - distance) / (0.48 * radius_mm))
    taper = t**3 * (10 - 15*t + 6*t**2)
    x = (offsets_mm / radius_mm + 1) * (cells / 2)
    center = np.floor(x + 0.5).astype(int)
    y = x - center
    weights = np.stack((0.5*(0.5-y)**2, 0.75-y**2, 0.5*(0.5+y)**2))
    offsets = np.array(list(product(range(3), repeat=3)))
    ids = (center[:, None, :] + offsets - 1) % cells
    factors = weights[offsets, :, np.arange(3)].prod(axis=1).T
    return ids, taper[:, None] * factors


@dataclass(frozen=True)
class ContactStep:
    force_n: np.ndarray
    displacement_mm: np.ndarray
    gap_mm: np.ndarray
    iterations: int


class ContactPatch:
    """Implicit Kelvin step with unilateral contact at fixed material sites."""

    def __init__(self, compliance, retardation_s):
        self.compliance = np.array(compliance, float, copy=True)
        if (self.compliance.ndim != 2 or self.compliance.shape[0] != self.compliance.shape[1]
                or not self.compliance.size or not np.isfinite(self.compliance).all()
                or not np.allclose(self.compliance, self.compliance.T)
                or np.linalg.eigvalsh(self.compliance).min() < -1e-10):
            raise ValueError("Expected a symmetric positive semidefinite compliance")
        if not np.isfinite(retardation_s) or retardation_s <= 0:
            raise ValueError("Retardation time must be positive")
        self.retardation_s = retardation_s
        self._u = np.zeros(len(self.compliance))

    def step(self, travel_mm, dt_s, *, tool_mm_n=0.055, tolerance_mm=1e-10, max_sweeps=2000):
        """Advance one sample interval. Positive travel enters the specimen.

        The returned gap includes tool compliance. A closed site has zero
        gap, an open site has zero normal force. Failed solves leave state intact.
        """
        travel = np.broadcast_to(np.asarray(travel_mm, float), self._u.shape)
        if (not np.isfinite(travel).all() or not np.isfinite([dt_s, tool_mm_n, tolerance_mm]).all()
                or min(dt_s, tool_mm_n, tolerance_mm) <= 0):
            raise ValueError("Invalid travel, time step, tool compliance or tolerance")
        beta = dt_s / (dt_s + self.retardation_s)
        free = (1 - beta) * self._u
        mobility = beta * self.compliance
        system = mobility + tool_mm_n * np.eye(len(free))
        rhs = travel - free
        force = np.zeros_like(free)
        sites = range(len(force))
        for sweep in range(max_sweeps):
            # Alternate the direction of projected Gauss-Seidel sweeps.
            for i in (sites if sweep % 2 == 0 else reversed(sites)):
                residual = rhs[i] - system[i] @ force
                force[i] = max(0.0, force[i] + residual / system[i, i])
            gap = system @ force - rhs
            error = np.where(force > 0, np.abs(gap), np.maximum(0, -gap))
            if error.max() <= tolerance_mm:
                self._u = free + mobility @ force
                return ContactStep(force, self._u.copy(), gap, sweep + 1)
        raise ArithmeticError("Contact complementarity did not converge")


def build_patch(points_mm, *, center_mm=(0, 0, 0), normal=(0, 0, 1), axis=(1, 0, 0),
                cells=20, radius_mm=20.0, thickness=1.0, compliance_mm_n=6.0,
                retardation_s=0.065, **material):
    """Gather the periodic response to a small, fixed contact stencil.

    Supply the representative wall thickness ratio for this patch. The
    optional material keywords are passed to tetrahedral_kernel.
    """
    sites = np.asarray(points_mm, float) - np.asarray(center_mm, float)
    if sites.ndim != 2 or sites.shape[1] != 3 or not len(sites) or not np.isfinite(sites).all():
        raise ValueError("Expected a nonempty array of material points with shape (m, 3)")
    frame = material_frame(normal, axis)
    if not isinstance(cells, (int, np.integer)) or cells <= 0:
        raise ValueError("Invalid cell count")
    h = 2 * radius_mm / cells
    kernel = tetrahedral_kernel(cells, h, **material)
    kernel += normal_kernel(cells, h, frame, thickness, compliance_mm_n)
    n = frame[:, 2]
    scalar = np.einsum("i,...ij,j->...", n, kernel, n)
    ids, weights = _binding(sites, cells, radius_mm)
    # This computes W G W^T without storing a dense lattice transfer matrix.
    reduced = np.empty((len(sites), len(sites)))
    for i in range(len(sites)):
        for j in range(i + 1):
            delta = ids[i, :, None] - ids[j, None, :]
            blocks = scalar[tuple(np.moveaxis(delta, -1, 0))]
            reduced[i, j] = reduced[j, i] = weights[i] @ blocks @ weights[j]
    return ContactPatch(reduced, retardation_s)
