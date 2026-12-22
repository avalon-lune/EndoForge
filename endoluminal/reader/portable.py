# SPDX-License-Identifier: Apache-2.0
"""Reconstruct material samples from the two-frame stereo geometry release."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np

# The seven NumPy archives are pinned independently from the code in the ZIP.
FILES = {
    "tracks/P1_V01/frames/0023.npz": "ad41b6777db977f79b70fdcd653774c07fcc3c0009f09a4bd13b410ae7a3e56b",
    "tracks/P1_V01/frames/0095.npz": "6d43307821893ddd61da9e6e0c11c3d6fd3e4274acc7e9b5447a9da561995471",
    "tracks/P1_V01/reference.npz": "897a14fc3f696f3fcf417aa6dfe6c54c82c8618213b47025426325f8f3379d5c",
    "views/V01/0023/geometry.npz": "5cffc69cb2f954730cb89e659aeda52f73066ef207902d1125f0701744159722",
    "views/V01/0095/geometry.npz": "e01f5290f56020c612fe3b165df010fb949a2ba60df3a93998b1e38a75448850",
    "views/V01/geometry.npz": "8f1f82d8591f3bae23dcbf7239ba32b7007e394ebda8e7010579ba00d2d9bcfc",
    "views/V01/rig.npz": "50e1c517214fd99771b533a838197199e219f6ed450b69ef7c62cb01d1f0ef9a",
}
STATUS = ("outside", "visible", "tool occlusion", "self-occlusion", "other occlusion", "unresolved")


def validate_inputs(root: Path) -> None:
    """Read only the seven pinned NumPy files before loading any NPZ arrays."""
    root = Path(root).resolve()
    for name, digest in FILES.items():
        p = root / name
        if not p.resolve().is_relative_to(root) or p.is_symlink() or not p.is_file():
            raise ValueError(f"Missing or external file: {name}")
        h = hashlib.sha256()
        with p.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                h.update(block)
        if digest != h.hexdigest():
            raise ValueError(f"File content differs: {name}")


def _load(path):
    with np.load(path, allow_pickle=False) as data:
        return {key: data[key] for key in data.files}


def bind(vertices, faces, vertex_ids, face_ids, weights):
    """Reconstruct each reference point using its own triangle and weights."""
    if (vertices.ndim != 2 or vertices.shape[1] != 3 or faces.ndim != 2
            or faces.shape[1] != 3 or face_ids.ndim != 1
            or any(x.dtype.kind not in "iu" for x in (faces, vertex_ids, face_ids))
            or vertices.dtype.kind != "f" or weights.dtype.kind != "f"
            or not np.isfinite(vertices).all()):
        raise ValueError("Expected finite real vertices, real weights and integer indices")
    if not (weights.shape == vertex_ids.shape == (len(face_ids), 3)):
        raise ValueError("Expected three vertex indices and weights per sample")
    if (not np.isfinite(weights).all() or (weights < 0).any()
            or not np.allclose(weights.sum(axis=1), 1, atol=1e-12, rtol=0)):
        raise ValueError("Invalid barycentric coordinates")
    if (np.any(face_ids < 0) or np.any(face_ids >= len(faces))
            or np.any(vertex_ids < 0) or np.any(vertex_ids >= len(vertices))
            or not np.array_equal(faces[face_ids], vertex_ids)):
        raise ValueError("Sample does not reference its recorded triangle")
    return np.einsum("ij,ijk->ik", weights, vertices[vertex_ids])


def first_hit(origin, direction, triangles, near_m):
    """Two-sided ray intersection. The camera-space direction has z = 1."""
    a = triangles[:, 0]
    b, c = triangles[:, 1] - a, triangles[:, 2] - a

    def dot(x, y):
        return np.einsum("ij,ij->i", x, y)

    p = np.cross(direction, c)
    det = dot(b, p)
    valid = np.abs(det) > 1e-21
    inv = 1 / np.where(valid, det, 1.0)
    s = origin - a
    q = np.cross(s, b)
    u = inv * dot(s, p)
    v = inv * (q @ direction)
    z = inv * dot(c, q)
    valid &= (u >= -1e-10) & (v >= -1e-10) & (u + v <= 1 + 1e-10) & (z > near_m)
    if not valid.any():
        return None
    face = int(np.argmin(np.where(valid, z, np.inf)))
    return face, float(z[face])


def project(camera, intrinsic, size, near):
    """Project only points beyond the near plane, then test the sensor edges."""
    in_front = camera[:, 2] > near
    uv = np.full((len(camera), 2), np.nan)
    uv[in_front] = ((camera[in_front] @ intrinsic.T)[:, :2]
                    / camera[in_front, 2, None])
    mask = in_front & ((uv >= 0) & (uv < size)).all(axis=1)
    return uv, mask


def classify(target_face, hit_face, obj):
    """Identify which surface blocks an in-view mucosal sample in this extract."""
    if target_face == hit_face and obj == 110:
        return 1
    if obj in (201, 202, 203, 204):
        return 2
    return 3 if obj == 110 else 4


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def inspect(root: Path, frame: int, sample: int) -> dict:
    """Verify complete arrays for one exposure and trace a selected sample."""
    if any(isinstance(i, bool) or not isinstance(i, (int, np.integer)) for i in (frame, sample)):
        raise ValueError("Frame and sample must be integers")
    frame, sample = int(frame), int(sample)
    if frame not in (23, 95):
        raise ValueError("This extract contains only frames 23 and 95")
    root = Path(root)
    validate_inputs(root)
    view = root / "views/V01"
    tracks = root / "tracks/P1_V01"
    rig = _load(view / "rig.npz")
    topology = _load(view / "geometry.npz")
    reference = _load(tracks / "reference.npz")
    mesh = _load(view / f"{frame:04d}/geometry.npz")
    recorded = _load(tracks / f"frames/{frame:04d}.npz")
    for source in (mesh, recorded):
        _require(abs(float(source["time_s"]) - frame / 30) < 1e-9, "Time mismatch")
    verts, faces = mesh["vertices_m"], topology["faces"]
    xyz = bind(verts, faces, reference["vertex_id"], reference["face_id"], reference["weight"])
    if not 0 <= sample < len(xyz):
        raise ValueError(f"Expected a sample index in 0..{len(xyz)-1}")
    _require(np.allclose(xyz, recorded["xyz_m"], rtol=0, atol=1e-8), "Position mismatch")
    _require(abs(float(rig["baseline_m"]) - 0.005) < 1e-12, "Incorrect baseline")
    _require(np.allclose(rig["T_CW"] @ rig["T_WC"], np.eye(4), atol=1e-12, rtol=0),
             "Non-inverse transforms")
    result = {"frame": frame, "sample": sample, "checked_samples": len(xyz),
              "world_mm": (1000 * xyz[sample]).tolist()}
    for eye, label in enumerate(("left", "right")):
        t = rig["T_CW"][eye]
        camera = xyz @ t[:3, :3].T + t[:3, 3]
        z = camera[:, 2]
        _require(np.allclose(z, recorded["z_m"][eye], rtol=0, atol=1e-8), "Axial depth mismatch")
        uv, active = project(camera, rig["K"][eye], rig["wh"], float(rig["near_m"]))
        _require(np.array_equal(active, recorded["status_hd"][eye] != 0), "Camera bounds mismatch")
        _require(np.allclose(uv[active], recorded["uv_hd"][eye, active], atol=2e-4, rtol=0),
                 "Projection mismatch")
        status = int(recorded["status_hd"][eye, sample])
        entry = {"status": STATUS[status], "axial_mm": float(z[sample] * 1000)}
        result[label] = entry
        if not status:
            continue
        origin = rig["T_WC"][eye, :3, 3]
        ray = (xyz[sample] - origin) / z[sample]
        hit = first_hit(origin, ray, verts[faces], float(rig["near_m"]))
        if hit is None:
            if status == 5:
                continue
            raise ValueError("Missing surface hit")
        face, depth = hit
        obj = int(topology["face_object_id"][face])
        _require(obj == int(recorded["first_object_id"][eye, sample]), "First object mismatch")
        _require(abs(depth - float(recorded["first_z_m"][eye, sample])) < 1e-8,
                 "First depth mismatch")
        _require(face == int(recorded["first_face"][eye, sample]), "First triangle mismatch")
        target = int(reference["face_id"][sample])
        _require(status == classify(target, face, obj), "Line-of-sight status mismatch")
        gap = (z[sample] - depth) * np.linalg.norm(ray)
        if status == 1:
            _require(abs(gap) <= 2e-6, "Visible sample does not coincide with first surface")
        else:
            _require(gap >= -2e-6, "Occluder is behind the sample")
        entry.update(first_object=obj, first_axial_mm=1000 * depth, first_face=face,
                     target_face=target, projection_px=uv[sample].tolist())
    return result


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1],
                     help="Extracted directory containing views/ and tracks/")
    cli.add_argument("--sample", type=int, default=78778)
    cli.add_argument("--frame", type=int, choices=(23, 95), default=23)
    args = cli.parse_args()
    try:
        print(json.dumps(inspect(args.root, args.frame, args.sample), indent=2, allow_nan=False))
    except (ValueError, OSError) as error:
        cli.error(str(error))


if __name__ == "__main__":
    main()
