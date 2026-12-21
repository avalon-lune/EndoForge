# SPDX-License-Identifier: Apache-2.0
"""Conservative optical film for a deforming material mesh.

The exchange law follows EndoForge Source/WetV30 with the opening head
correction in Source/Optics70. This implementation uses welded vertices,
mesh-derived normals and an analytic, material-locked relief pattern.
"""

from dataclasses import dataclass
import heapq
import numpy as np

from ..model.section import dot, points, surface_metrics, topology, unit


@dataclass(frozen=True)
class FilmFrame:
    area_mm2: np.ndarray
    volume_mm3: np.ndarray
    height_um: np.ndarray
    pressure_kPa: np.ndarray
    squeeze: np.ndarray
    net_flux_mm3: np.ndarray  # signed transfer over this interval
    relief_um: np.ndarray
    normal: np.ndarray       # mechanical normal
    wet_normal: np.ndarray   # optical normal


def _bend(curvature):
    return curvature / (0.18 + np.abs(curvature))


def _pattern(x, period_mm):
    # A smooth synthetic field bounded by unity, fixed to reference positions.
    phase = x * (2 * np.pi / period_mm)
    return (np.sin(phase[:, 0] + 0.37 * phase[:, 2]) *
            np.cos(phase[:, 1] - 0.23 * phase[:, 0]))


class SurfaceFilm:
    """A closed graph of liquid reservoirs. Lengths are in mm unless labelled."""

    def __init__(self, reference_mm, triangles, *, depth_um=44.0, initial_um=None,
                 opening_mm=None, gravity_per_mm=0.105, relief_um=14.0):
        if (not np.isfinite([depth_um, gravity_per_mm, relief_um]).all()
                or depth_um <= 0 or relief_um < 0):
            raise ValueError("Invalid film parameters")
        x = points(reference_mm)
        self.n = len(x)
        self.faces, edges, _ = topology(triangles, self.n)
        self.i, self.j = edges.T
        self.depth_mm = depth_um / 1000
        self.gravity = gravity_per_mm
        self.relief = relief_um * _pattern(x, 0.62)
        _, area, normal = surface_metrics(x, self.faces)
        self.rest_area = area
        distance = x[self.j] - x[self.i]
        self.rest_d2 = dot(distance, distance)
        alignment = (1 + dot(normal[self.i], normal[self.j])) * 0.5
        self.weight = (0.04 + 0.96 * alignment**2) / (0.45 + self.rest_d2)
        self.degree = self._both(self.weight)
        self.rest_bend = _bend(self._curvature(distance, normal))
        if initial_um is None:
            initial_um = depth_um * (1 - 0.21 * self.rest_bend + 0.18 * _pattern(x, 1.52))
        initial = np.broadcast_to(np.asarray(initial_um, dtype=float), (self.n,))
        if np.any(initial <= 0) or not np.isfinite(initial).all():
            raise ValueError("Initial film height must be finite and positive")
        self.rest_volume = area * initial / 1000
        self.volume = self.rest_volume.copy()
        self.squeeze = np.zeros(self.n)
        # The sum of incident capacities cannot exceed the node's initial
        # volume. Limiting both ends of an edge then bounds all simultaneous flows.
        budget = self.rest_volume / self.degree
        self.capacity = self.weight * np.minimum(budget[self.i], budget[self.j])
        opening = x if opening_mm is None else points(opening_mm, self.n)
        self.z0 = opening[:, 2].copy()
        _, a0, n0 = surface_metrics(opening, self.faces)
        self.bias = self._potential(opening, a0, n0, self.squeeze)
        self._neighbors = None

    def _both(self, values):
        return (np.bincount(self.i, values, minlength=self.n)
                + np.bincount(self.j, values, minlength=self.n))

    def _curvature(self, delta, normal):
        jump = normal[self.j] - normal[self.i]
        local = dot(delta, jump) / (0.08**2 + dot(delta, delta))
        return self._both(self.weight * local) / self.degree

    def footprint(self, seed, force_N, radius_mm):
        """Spread one positive contact on material paths of length < radius_mm."""
        if (not isinstance(seed, (int, np.integer)) or not 0 <= seed < self.n
                or not np.isfinite([radius_mm, force_N]).all() or radius_mm <= 0
                or force_N < 0):
            raise ValueError("Invalid contact seed, load or radius")
        if self._neighbors is None:
            self._neighbors = [[] for _ in range(self.n)]
            for a, b, length in zip(self.i, self.j, np.sqrt(self.rest_d2)):
                self._neighbors[a].append((b, length))
                self._neighbors[b].append((a, length))
        distance = np.full(self.n, float(radius_mm))
        distance[seed] = 0
        queue = [(0.0, seed)]
        while queue:
            path, site = heapq.heappop(queue)
            if path > distance[site]:
                continue
            for other, length in self._neighbors[site]:
                candidate = path + length
                if candidate < distance[other]:
                    distance[other] = candidate
                    heapq.heappush(queue, (candidate, other))
        shape = self.rest_area * (1 - (distance / radius_mm)**2)**2
        return force_N * shape / shape.sum()

    def _potential(self, x, area, normal, squeeze):
        ratio = area / self.rest_area
        delta = x[self.j] - x[self.i]
        bending = _bend(self._curvature(delta, normal)) - self.rest_bend
        excess = (self.volume - self.rest_volume * ratio) / (area * self.depth_mm)
        return (excess + 0.36 * bending + 1.42 * squeeze
                + 0.21 * np.clip(1 - ratio, -0.57, 0.57))

    def _exchange(self, x, potential, dt):
        i, j = self.i, self.j
        delta = x[j] - x[i]
        ratio = self.volume / self.rest_volume
        wetness = np.clip((ratio[i] + ratio[j]) / 2, 0.2, 1.5)
        stretch2 = dot(delta, delta) / self.rest_d2
        transmission = np.clip(wetness**3 / (0.12 + 0.88 * stretch2), 0.15, 1.85)
        mobility = min(0.40, -np.expm1(-dt / 0.156))
        head = potential + self.gravity * (x[:, 2] - self.z0)
        trial = mobility * transmission * (head[i] - head[j])
        forward = np.minimum(ratio[i] - 0.16, 2.5 - ratio[j])
        reverse = np.minimum(ratio[j] - 0.16, 2.5 - ratio[i])
        flow = self.capacity * np.clip(trial, -reverse, forward)
        return (np.bincount(j, flow, minlength=self.n)
                - np.bincount(i, flow, minlength=self.n))

    def _shade(self, x, normal, height, ratio, squeeze):
        thinning = (height - self.rest_volume / self.rest_area) / self.depth_mm
        activity = (ratio - 1)**2 + thinning**2 + (0.5 * squeeze)**2
        relief = self.relief * activity / (0.11**2 + activity)
        optical = height + relief / 1000
        delta = x[self.j] - x[self.i]
        change = optical[self.j] - optical[self.i]
        scale = self.weight * change / (0.07**2 + dot(delta, delta))
        gradient = np.stack([self._both(row * scale) for row in delta.T], axis=1)
        gradient *= (2.65 / self.degree)[:, None]
        gradient -= normal * dot(normal, gradient)[:, None]
        limit = np.tan(np.deg2rad(3.0))
        gradient /= np.sqrt(1 + dot(gradient, gradient) / limit**2)[:, None]
        return relief, unit(normal - gradient)

    def advance(self, xyz_mm, dt_s, load_N=None):
        """Advance one interval using mean normal loads integrated per vertex.

        A zero step samples the current state. Results are detached arrays and
        may be stored by the caller independently of subsequent updates.
        """
        if not np.isfinite(dt_s) or dt_s < 0:
            raise ValueError("The time interval must be finite and nonnegative")
        x = points(xyz_mm, self.n)
        load = np.zeros(self.n) if load_N is None else np.asarray(load_N, dtype=float)
        if load.shape != (self.n,) or not np.isfinite(load).all() or np.any(load < 0):
            raise ValueError("Expected a nonnegative scalar force at every node")
        _, area, normal = surface_metrics(x, self.faces)
        pressure = 1000 * load / area
        target = pressure / (24 + pressure)
        tau = np.where(target > self.squeeze, 0.075, 0.32)
        response = self.squeeze + (target - self.squeeze) * -np.expm1(-dt_s / tau)
        potential = self._potential(x, area, normal, response) - self.bias
        flux = self._exchange(x, potential, dt_s)
        volume = self.volume + flux
        if (not np.isfinite(volume).all() or np.any(volume < (0.16 - 1e-10) * self.rest_volume)
                or np.any(volume > (2.5 + 1e-10) * self.rest_volume)
                or not np.isclose(volume.sum(), self.rest_volume.sum(), rtol=1e-10, atol=0)):
            raise ArithmeticError("Film inventory out of bounds")
        height = volume / area
        relief, wet = self._shade(x, normal, height, area / self.rest_area, response)
        self.volume = volume.copy()
        self.squeeze = response.copy()
        return FilmFrame(area, volume, 1000 * height, pressure, response, flux,
                         relief, normal, wet)
