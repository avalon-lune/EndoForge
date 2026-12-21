# SPDX-License-Identifier: Apache-2.0
"""Self-contained glTF 2.0 snapshot of the current material surface."""

import base64
import json
from pathlib import Path

import numpy as np

from ..model.section import points, surface_metrics, topology, unit
from ..optics.film import FilmFrame


def _y_up(x):
    # Rotate +Z up to +Y up without reflecting the winding.
    return x[:, [0, 2, 1]] * [1, 1, -1]


def _rim(upper, lower, faces):
    oriented = np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]])
    _, first, counts = np.unique(np.sort(oriented, axis=1), axis=0,
                                 return_index=True, return_counts=True)
    i, j = oriented[first[counts == 1]].T
    if not len(i):
        return None
    quads = np.stack((upper[i], lower[i], lower[j], upper[j]), axis=1)
    triangles = quads[:, [[0, 1, 2], [0, 2, 3]]].reshape(-1, 3, 3)
    a, b, c = triangles.transpose(1, 0, 2)
    normals = unit(np.cross(b - a, c - a))
    vertices = triangles.reshape(-1, 3)
    return vertices, np.repeat(normals, 3, axis=0), np.arange(len(vertices)).reshape(-1, 3)


def write_gltf(path, xyz_mm, triangles, frame: FilmFrame, *, lower_mm=None):
    """Create a new .gltf file with embedded geometry and per-vertex film data.

    xyz_mm gives the upper skin used by SurfaceFilm. An optional paired lower
    skin closes the sheet with a dry underside and flat-shaded boundary walls.
    """
    path = Path(path)
    if path.suffix.lower() != ".gltf":
        raise ValueError("Expected a .gltf destination")
    x = points(xyz_mm)
    f, _, _ = topology(triangles, len(x))
    height = np.asarray(frame.height_um)
    squeeze = np.asarray(frame.squeeze)
    if (height.shape != (len(x),) or squeeze.shape != (len(x),)
            or np.any(height < 0) or np.any((squeeze < 0) | (squeeze > 1))):
        raise ValueError("Expected one height and squeeze sample per material vertex")
    binary = bytearray()
    views, accessors, primitives = [], [], []

    def add(values, kind, *, bounds=False, index=False):
        data = np.ascontiguousarray(values, dtype="<u4" if index else "<f4")
        if not np.isfinite(data).all():
            raise ValueError("Nonfinite glTF data")
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=data.nbytes,
                          target=34963 if index else 34962))
        binary.extend(data.tobytes())
        item = dict(bufferView=len(views) - 1, componentType=5125 if index else 5126,
                    count=len(data), type=kind)
        if bounds:
            item.update(min=data.min(axis=0).tolist(), max=data.max(axis=0).tolist())
        accessors.append(item)
        return len(accessors) - 1

    def primitive(xyz, normal, faces, material):
        attributes = dict(POSITION=add(_y_up(xyz) * 0.001, "VEC3", bounds=True),
                          NORMAL=add(_y_up(unit(normal)), "VEC3"))
        primitives.append(dict(attributes=attributes, material=material,
                               indices=add(faces.ravel(), "SCALAR", index=True)))
        return attributes

    top = primitive(x, points(frame.wet_normal, len(x)), f, 0)
    top["_FILM_UM"] = add(height, "SCALAR")
    top["_SQUEEZE"] = add(squeeze, "SCALAR")
    top["_MECHANICAL_NORMAL"] = add(_y_up(unit(points(frame.normal, len(x)))), "VEC3")
    # Linear RGB. Contact raises the warm highlight for a qualitative view.
    colors = (np.array([0.50, 0.155, 0.125]) + squeeze[:, None] * [0.30, 0.27, 0.16]
              + np.minimum(height / 100, 1)[:, None] * [0.15, 0.065, 0.045])
    top["COLOR_0"] = add(colors, "VEC3")
    materials = [dict(name="Optical surface", doubleSided=True, pbrMetallicRoughness=dict(
        metallicFactor=0, roughnessFactor=0.22))]
    if lower_mm is not None:
        lower = points(lower_mm, len(x))
        _, _, normal = surface_metrics(lower, f)
        primitive(lower, -normal, f[:, ::-1], 1)
        rim = _rim(x, lower, f)
        if rim is not None:
            primitive(*rim, 1)
        materials.append(dict(name="Underside", doubleSided=True, pbrMetallicRoughness=dict(
            baseColorFactor=[0.45, 0.135, 0.115, 1], metallicFactor=0, roughnessFactor=0.42)))
    uri = "data:application/octet-stream;base64," + base64.b64encode(binary).decode("ascii")
    doc = dict(asset=dict(version="2.0", generator="EndoForge"),
               scene=0, scenes=[dict(nodes=[0])], nodes=[dict(name="Fold", mesh=0)],
               meshes=[dict(primitives=primitives)], materials=materials,
               accessors=accessors, bufferViews=views,
               buffers=[dict(uri=uri, byteLength=len(binary))])
    with path.open("x", encoding="utf-8") as stream:
        json.dump(doc, stream, allow_nan=False, separators=(",", ":"))
