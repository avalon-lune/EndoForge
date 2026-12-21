# SPDX-License-Identifier: Apache-2.0
"""Pack EndoForge vertex records and reproduce the optical UV correction on CPU.

Conventions follow Source/LookV40/film_export.py, Source/Optics70/precision.py
and the optical stream contract of the V7.0 scene. No engine binding is needed.
"""

from dataclasses import dataclass
import numpy as np

from ..model.section import dot, points, unit
from ..optics.film import FilmFrame


_SCALE = 524272.0
_TAG = np.array([1 / 64, 0.0])


def _swap(v):
    # Coordinate conversion has determinant -1, so tangent handedness flips.
    return v[:, [1, 0, 2]]


def _signs(values, n):
    signs = np.broadcast_to(np.asarray(values, dtype=float), (n,))
    if not np.all(np.abs(signs) == 1):
        raise ValueError("Each tangent sign must be +1 or -1")
    return signs


@dataclass(frozen=True)
class VertexStreams:
    """One frame. The tangent signs belong to the static mesh and stay external."""
    motion: np.ndarray     # 3 x N x 3 little-endian float32
    film: np.ndarray       # N x 2 uint8
    base: np.ndarray       # N x 2 little-endian int16
    tangent_sign: np.ndarray  # N, engine-space sign

    def blocks(self):
        return self.motion.tobytes(), self.film.tobytes(), self.base.tobytes()

    @classmethod
    def read(cls, motion, film, base, *, engine_sign):
        """Read exactly one block of each type, in the static vertex order."""
        n, extra = divmod(len(motion), 36)
        if not n or extra or len(film) != 2 * n or len(base) != 4 * n:
            raise ValueError("Inconsistent motion, film or substrate block length")
        streams = cls(np.frombuffer(motion, dtype="<f4").reshape(3, n, 3),
                      np.frombuffer(film, dtype="u1").reshape(n, 2),
                      np.frombuffer(base, dtype="<i2").reshape(n, 2),
                      _signs(engine_sign, n))
        _, normal, tangent = streams.motion
        if (not np.isfinite(streams.motion).all() or np.any(np.abs(dot(normal, tangent)) > 1e-5)
                or not np.allclose(dot(normal, normal), 1.0)
                or not np.allclose(dot(tangent, tangent), 1.0)):
            raise ValueError("Invalid motion block or nonorthogonal shading frame")
        return streams


def encode_frame(xyz_mm, frame: FilmFrame, tangent, *, sign=1):
    """Convert right-handed material XYZ and tangent signs to engine YXZ in cm."""
    x = points(xyz_mm)
    n = len(x)
    dry = unit(points(frame.normal, n))
    wet = unit(points(frame.wet_normal, n))
    t = points(tangent, n)
    t = unit(t - dot(t, wet)[:, None] * wet)
    height = np.asarray(frame.height_um)
    squeeze = np.asarray(frame.squeeze)
    if (height.shape != (n,) or squeeze.shape != (n,)
            or not np.isfinite([height, squeeze]).all() or np.any(height < 0)
            or np.any((squeeze < 0) | (squeeze > 1))):
        raise ValueError("Invalid optical height or squeeze")
    film = np.column_stack((np.minimum(1, height / 100), squeeze))
    wet, dry, t = _swap(wet), _swap(dry), _swap(t)
    motion = np.stack((_swap(x) / 10, wet, t)).astype("<f4")
    base = np.column_stack((dot(dry, t), dot(dry, np.cross(wet, t))))
    if np.any(dot(wet, dry) <= 0) or np.max(np.abs(base)) >= 1 / 16:
        raise ValueError("The substrate normal exceeds the signed slope range")
    return VertexStreams(motion, np.rint(film * 255).astype("u1"),
                         np.rint(base * _SCALE).astype("<i2"), -_signs(sign, n))


def _basis(normal, tangent, sign):
    """CPU model of a signed eight-bit tangent frame."""
    z = np.floor(127 * normal + 0.5) / 127
    t = np.floor(127 * tangent + 0.5) / 127
    y = np.cross(z, t) * sign[:, None]
    return np.cross(y, z) * sign[:, None], y, z


@dataclass(frozen=True)
class MeshChannels:
    position_cm: np.ndarray
    normal: np.ndarray
    tangent: np.ndarray
    tangent_sign: np.ndarray
    uv1: np.ndarray
    uv2: np.ndarray
    uv3: np.ndarray

    def reconstruct(self):
        """Return corrected coat and substrate normals in engine coordinates."""
        x, y, z = _basis(self.normal, self.tangent, self.tangent_sign)

        def recover(uv):
            return unit(z + uv[:, :1] * x + uv[:, 1:] * y)

        return recover(self.uv2.astype(float) - _TAG), recover(self.uv3.astype(float))

    def roughness(self, gloss=0.2):
        """Top-coat roughness for a scalar or per-vertex neutral gloss swatch."""
        g = np.broadcast_to(np.asarray(gloss, dtype=float), (len(self.uv1),))
        if not np.isfinite(g).all() or np.any((g < 0) | (g > 1)):
            raise ValueError("Gloss must lie between zero and one")
        height, squeeze = self.uv1.T
        attenuation = np.clip(2.6 * height - 0.54 - 0.63 * squeeze, 0, 1)
        base = np.maximum(0.047, 0.58 * g + 0.08 - 0.132 * attenuation)
        return np.minimum(1, base + squeeze * (g + 0.22) * 0.095)


def mesh_channels(streams: VertexStreams):
    """Supply the dynamic vertex channels for one procedural mesh section."""
    xyz, wet, tangent = streams.motion.astype(float)
    a, b = (streams.base.astype(float) / _SCALE).T
    dry = (wet * np.sqrt(1 - a**2 - b**2)[:, None] + tangent * a[:, None]
           + np.cross(wet, tangent) * b[:, None])
    x, y, z = _basis(wet, tangent, streams.tangent_sign)

    def residual(target):
        # Normalize the tangent-plane coordinates so the unscaled z coefficient
        # is one, even when the quantized axes have unequal lengths.
        scale = dot(z, z) / dot(target, z)
        return np.column_stack([scale * dot(axis, target) / dot(axis, axis)
                                for axis in (x, y)])

    return MeshChannels(xyz, wet, tangent, streams.tangent_sign,
                        streams.film.astype(float) / 255,
                        (residual(wet) + _TAG).astype("<f2"),
                        residual(dry).astype("<f2"))
