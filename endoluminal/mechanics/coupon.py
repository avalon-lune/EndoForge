# SPDX-License-Identifier: Apache-2.0
"""A bonded P1 coupon in radial compression, with stresses in kPa and time in s.

The side faces carry zero resultant traction. One thickness constraint couples
the eight intervals. The loading protocol and equations are in notes/compression.md.
"""

from dataclasses import dataclass
from pathlib import Path

import numpy as np


LAYERS = Path(__file__).resolve().parents[1] / "fixtures" / "coupon" / "layers.csv"
LAYER_HEADER = "volume_fraction,mu_kPa,K_kPa,k_L_kPa,k_C_kPa,fast_tau_s"
STEPS = 240
CYCLES = 10
PEAK_COMPRESSION = 0.60
BARRIER = 3.2
BAND_FRACTION = 0.6304881614457206
RADIAL_KPA = 23.0 * 1000.0  # MPa to kPa
ARM_WEIGHTS = np.array([0.85, 0.45])
DIAG = np.arange(3)
IDENTITY = np.eye(3)


@dataclass(frozen=True)
class CompressionCurve:
    """The tenth loading branch, including its start at zero compression."""

    rate_per_s: float
    compression: np.ndarray
    stress_kpa: np.ndarray
    stretches: np.ndarray  # One row per sample. Columns L, C, then R1 through R8.
    min_j_all_steps: float  # Includes all nine conditioning cycles.

    @property
    def volume_ratios(self) -> np.ndarray:
        """Return J = det(F) in each interval on the recorded branch."""
        return self.stretches[:, :2].prod(axis=1, keepdims=True) * self.stretches[:, 2:]


@dataclass(frozen=True)
class _History:
    shape: np.ndarray
    arms: np.ndarray
    radial: np.ndarray
    radial_lag: np.ndarray
    extension: float
    extension_lag: float

    @classmethod
    def at_rest(cls):
        return cls(np.zeros((8, 3)), np.zeros((8, 2, 3)), np.zeros(8), np.zeros(8), 0.0, 0.0)


def _ramp(dt, tau):
    """Coefficients for z' = q' - z/tau over a linear ramp of q."""
    x = dt / np.asarray(tau)
    return np.exp(-x), -np.expm1(-x) / x


class _Coupon:
    def __init__(self, dt):
        with LAYERS.open(encoding="utf-8") as stream:
            if stream.readline().strip() != LAYER_HEADER:
                raise ValueError("Unexpected layer columns or units")
            data = np.loadtxt(stream, delimiter=",")
        if data.shape != (8, 6) or not np.isfinite(data).all() or np.any(data <= 0):
            raise ValueError("Expected eight rows of positive finite material parameters")
        weights, self.mu, self.bulk, k_l, k_c, fast_tau = data.T
        if abs(weights.sum() - 1.0) > 1e-12:
            raise ValueError("Reference volume fractions must sum to one")

        # Each interval sees the same L and C stretches and its own R stretch.
        self.mapping = np.zeros((8, 3, 10))
        self.mapping[:, 0, 0] = self.mapping[:, 1, 1] = 1.0
        self.mapping[:, 2, 2:] = np.eye(8)
        self.assemble = (self.mapping * weights[:, None, None]).reshape(-1, 10).T
        self.thickness = np.r_[0.0, 0.0, weights]

        self.fiber_k = np.column_stack((k_l, k_c, np.zeros(8)))
        self.eta = (self.mu + 0.12 * (k_l + k_c))[:, None]
        self.decay, self.gain = _ramp(dt, np.column_stack((fast_tau, np.full(8, 98.0))))
        self.kelvin = 0.00045 / dt
        self.shape_gain = (self.gain @ ARM_WEIGHTS + self.kelvin)[:, None, None]
        self.radial_decay, self.radial_gain = _ramp(dt, 0.62)
        self.fiber_decay, self.fiber_gain = _ramp(dt, 0.72)

    def _elastic(self, lam, j):
        # Volumetric stress uses J dW/dJ. Its derivative is factored near J = 1.
        change = j - 1
        pressure = self.bulk * (
            j * change + 2 * BARRIER * (j + 1) * change**3 / j**2
        )
        stiffness = self.bulk * (
            j * (2 * j - 1) + 4 * BARRIER * change**2 * (j**2 + j + 1) / j**2
        )
        extension = np.maximum(lam - 1, 0)
        stress = self.mu[:, None] * lam + (pressure - self.mu)[:, None] / lam
        stress += self.fiber_k * extension * (1 + 2.6 * extension**2)
        tangent = stiffness[:, None, None] / (lam[:, :, None] * lam[:, None, :])
        tangent[:, DIAG, DIAG] += (
            self.mu[:, None] - (pressure - self.mu)[:, None] / lam**2
            + self.fiber_k * (1 + 7.8 * extension**2) * (extension > 0)
        )

        # At high stretch, additional fibers contribute only in tension.
        for axis, modulus, onset in (
            (0, 517.0 * (1 - BAND_FRACTION), 0.385),
            (0, 1062.0 * BAND_FRACTION, 0.669),
            (1, 192.0, 1.098),
        ):
            extra = lam[0, axis] - 1 - onset
            stress[:, axis] += modulus * max(extra, 0)
            tangent[:, axis, axis] += modulus * (extra > 0)
        return stress, tangent

    def _shape_memory(self, lam, old, stress, tangent):
        mean = (lam**2).mean(axis=1, keepdims=True)
        root = np.sqrt(mean)
        shape = (lam**2 - mean) / (2 * root)
        change = shape - old.shape
        arms = self.decay[:, :, None] * old.arms + self.gain[:, :, None] * change[:, None, :]
        lag = ARM_WEIGHTS @ arms + self.kelvin * change
        lag -= lag.mean(axis=1, keepdims=True)

        # Differentiate the shape measure with respect to the three stretches.
        # The tangent includes both the curvature of D and the change in lag.
        shift = (lag * shape).sum(axis=1, keepdims=True) / (3 * root)
        slope = (lag - shift) / root
        stress += 2 * self.eta * lam * slope
        grad = (IDENTITY - 1 / 3 - (shape / (3 * root))[:, :, None]) * (lam / root)[:, None, :]
        curvature = shift[:, :, None] - (lag[:, :, None] + lag[:, None, :]) / 3
        curvature *= lam[:, :, None] * lam[:, None, :] / (mean * root)[:, :, None]
        tangent += 2 * self.eta[:, :, None] * (
            slope[:, :, None] * IDENTITY
            + curvature
            + self.shape_gain * (grad.transpose(0, 2, 1) @ grad)
        )
        return shape, arms

    def response(self, stretches, old):
        """Evaluate a trial using only the last converged history."""
        lam = self.mapping @ stretches
        j = lam.prod(axis=1)
        if np.any(lam <= 0) or np.any(j <= 0) or not np.isfinite(j).all():
            raise ArithmeticError("Each stretch and volume ratio must be positive and finite")
        stress, tangent = self._elastic(lam, j)
        shape, arms = self._shape_memory(lam, old, stress, tangent)

        # Keep signed memory through unloading, even when a branch exerts no stress.
        radial = np.maximum(0.50 - lam[:, 2], 0)
        radial_lag = self.radial_decay * old.radial_lag + self.radial_gain * (radial - old.radial)
        active = np.where(radial > 0, np.maximum(radial_lag, 0), 0)
        stress[:, 2] -= RADIAL_KPA * active**2
        tangent[:, 2, 2] += 2 * RADIAL_KPA * self.radial_gain * active

        extension = max(lam[0, 0] - 1 - 0.372, 0)
        fiber_lag = (
            self.fiber_decay * old.extension_lag + self.fiber_gain * (extension - old.extension)
        )
        if extension > 0 and fiber_lag > 0:
            stress[:, 0] += 2304.0 * BAND_FRACTION * fiber_lag
            tangent[:, 0, 0] += 2304.0 * BAND_FRACTION * self.fiber_gain

        next_history = _History(shape, arms, radial, radial_lag, extension, fiber_lag)
        force = self.assemble @ stress.ravel()
        jacobian = self.assemble @ (tangent @ self.mapping).reshape(-1, 10)
        return force, jacobian, j, next_history


def _advance(model, state, compression, max_iterations):
    # The last unknown is signed engineering stress, positive in compression.
    trial, history = state
    trial = trial.copy()
    jacobian = np.zeros((11, 11))
    jacobian[-1, :-1] = jacobian[:-1, -1] = model.thickness
    residual = np.empty(11)
    for _ in range(max_iterations):
        force, tangent, j, updated = model.response(trial[:-1], history)
        residual[:-1] = force + model.thickness * trial[-1]
        residual[-1] = model.thickness @ trial[:-1] - (1 - compression)
        error = np.max(np.abs(residual))
        if error < 2e-9:
            return (trial, updated), j.min()
        jacobian[:-1, :-1] = tangent
        delta = np.linalg.solve(jacobian, residual)
        trial -= delta / max(1.0, np.max(np.abs(delta[:-1])) / 0.04)
    raise ArithmeticError(
        f"Newton solver failed at compression {compression:g} after {max_iterations} "
        f"iterations (maximum residual {error:.3g})"
    )


def simulate(rate_per_s: float, *, max_iterations: int = 30) -> CompressionCurve:
    """Run nine conditioning cycles and the tenth loading ramp at a fixed rate."""
    rate = float(rate_per_s)
    if not np.isfinite(rate) or rate <= 0:
        raise ValueError("Compression rate must be positive and finite")
    if not isinstance(max_iterations, int) or max_iterations < 1:
        raise ValueError("The Newton iteration limit must be a positive integer")
    dt = PEAK_COMPRESSION / STEPS / rate
    if not np.isfinite(dt) or dt <= 0:
        raise ValueError("Rate lies outside the representable time step range")

    with np.errstate(over="raise", invalid="raise", divide="raise"):
        model = _Coupon(dt)
        state = (np.r_[np.ones(10), 0.0], _History.at_rest())
        start = 2 * (CYCLES - 1) * STEPS
        loading = np.empty((STEPS + 1, 11))
        min_j = np.inf
        # A turning point belongs to both adjacent ramps. Advance it only once.
        for k in range(start + STEPS + 1):
            index = STEPS - abs(k % (2 * STEPS) - STEPS)
            compression = PEAK_COMPRESSION * index / STEPS
            state, j = _advance(model, state, compression, max_iterations)
            min_j = min(min_j, j)
            if k >= start:
                loading[k - start] = state[0]

    grid = PEAK_COMPRESSION * np.arange(STEPS + 1) / STEPS
    return CompressionCurve(rate, grid, loading[:, -1], loading[:, :-1], float(min_j))
