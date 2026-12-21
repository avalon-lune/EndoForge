# SPDX-License-Identifier: Apache-2.0
"""Transport, vertex encoding and glTF integration checks on synthetic meshes."""

import base64
from dataclasses import replace
import json
from pathlib import Path
import tempfile
import unittest

import numpy as np

from colon.examples.fold import run, specimen
from colon.model.section import dot
from colon.optics.film import SurfaceFilm
from colon.unreal.streams import VertexStreams, encode_frame, mesh_channels


def max_angle(a, b):
    return np.degrees(np.arctan2(np.linalg.norm(np.cross(a, b), axis=1), dot(a, b))).max()


class FilmChecks(unittest.TestCase):
    def setUp(self):
        self.x = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0]], float)
        self.f = np.array([[0, 1, 3], [0, 3, 2]])

    def test_no_leaks_between_nearby_material_components(self):
        x = np.vstack([self.x, self.x + [0, 0, 0.001]])
        film = SurfaceFilm(x, np.vstack([self.f, self.f + 4]))
        load = film.footprint(0, 0.25, radius_mm=1.8)
        self.assertAlmostEqual(load.sum(), 0.25)
        np.testing.assert_array_equal(load[4:], 0)
        initial = film.advance(x, 0)
        for step in range(80):
            current = x.copy()
            current[:4] *= [0.4 + (step % 3), 0.8, 1]
            frame = film.advance(current, 0.8, load)
            self.assertAlmostEqual(frame.pressure_kPa @ frame.area_mm2 / 1000, 0.25)
            self.assertAlmostEqual(frame.volume_mm3[:4].sum(), initial.volume_mm3[:4].sum())
            np.testing.assert_array_equal(frame.volume_mm3[4:], initial.volume_mm3[4:])
            ratio = frame.volume_mm3 / initial.volume_mm3
            self.assertTrue(np.all((ratio >= 0.16 - 1e-12) & (ratio <= 2.5 + 1e-12)))
            self.assertLess(max_angle(frame.normal, frame.wet_normal), 3.0)

    def test_opening_bias_and_pressure_history(self):
        x = self.x.copy()
        x[3] += [0.2, 0.2, 0.3]
        film = SurfaceFilm(self.x, self.f, opening_mm=x)
        initial = film.advance(x, 0)
        for _ in range(5):
            steady = film.advance(x, 1 / 15)
            np.testing.assert_array_equal(steady.volume_mm3, initial.volume_mm3)
        pressure_load = 24 * initial.area_mm2 / 1000
        loaded = film.advance(x, 0.075, pressure_load)
        np.testing.assert_allclose(loaded.squeeze, 0.5 * (1 - np.exp(-1)))
        released = film.advance(x, 0.32)
        np.testing.assert_allclose(released.squeeze, loaded.squeeze / np.e)
        with self.assertRaises(ValueError):
            film.advance(x, 0.1, -pressure_load)

    def test_gravity_and_uniform_translation(self):
        rotated = self.x[:, [2, 1, 0]]
        for gravity in (0.105, 0.0, -0.105):
            film = SurfaceFilm(self.x, self.f, gravity_per_mm=gravity)
            steady = film.advance(self.x + [2, 4, 7], 0.05)
            np.testing.assert_array_equal(steady.net_flux_mm3, 0)
            frame = film.advance(rotated, 0.05)
            moment = frame.net_flux_mm3 @ rotated[:, 2]
            self.assertEqual(np.sign(moment), -np.sign(gravity))
            self.assertAlmostEqual(frame.net_flux_mm3.sum(), 0)

    def test_relief_has_no_effect_on_inventory_or_geometry(self):
        s, _, _, _ = specimen(7, 6)
        x = s.mid_mm.copy()
        a = SurfaceFilm(x, s.faces, relief_um=0)
        b = SurfaceFilm(x, s.faces, relief_um=14)
        load = a.footprint(12, 0.75, radius_mm=3)
        first, second = [film.advance(x, 0.24, load) for film in (a, b)]
        np.testing.assert_array_equal(first.volume_mm3, second.volume_mm3)
        np.testing.assert_array_equal(first.normal, second.normal)
        np.testing.assert_array_equal(x, s.mid_mm)
        self.assertGreater(max_angle(first.wet_normal, second.wet_normal), 0.001)


class AdapterChecks(unittest.TestCase):
    def test_block_sizes_precision_and_handedness(self):
        section, grid, _, _ = specimen(9, 8)
        x = section.mid_mm
        tangents = np.gradient(x[grid], axis=1).reshape(-1, 3)
        film = SurfaceFilm(x, section.faces)
        frame = film.advance(x, 0.2, film.footprint(22, 0.14, 2.5))
        signs = np.where(np.arange(len(x)) % 2, 1, -1)
        records = encode_frame(x, frame, tangents, sign=signs)
        np.testing.assert_array_equal(records.tangent_sign, -signs)
        blocks = records.blocks()
        self.assertEqual([len(a) for a in blocks], [36 * len(x), 2 * len(x), 4 * len(x)])
        parsed = VertexStreams.read(*blocks, engine_sign=-signs)
        channels = mesh_channels(parsed)
        np.testing.assert_allclose(channels.position_cm * 10, x[:, [1, 0, 2]], atol=1e-6)
        wet, dry = channels.reconstruct()
        self.assertLess(max_angle(wet[:, [1, 0, 2]], frame.wet_normal), 0.001)
        self.assertLess(max_angle(dry[:, [1, 0, 2]], frame.normal), 0.002)
        gloss = channels.roughness()
        self.assertTrue(np.all((gloss >= 0.047) & (gloss <= 1)))
        with self.assertRaises(ValueError):
            VertexStreams.read(blocks[0], blocks[1], blocks[2][:-1], engine_sign=-signs)
        with self.assertRaises(ValueError):
            encode_frame(x, replace(frame, squeeze=-np.ones(len(x))), tangents)

    def test_complete_example_and_embedded_gltf(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "state.gltf"
            report = run(path)
            self.assertLessEqual(report["max_free_residual_N"], 1e-6)
            self.assertLess(abs(report["film_volume_change_mm3"]), 1e-12)
            doc = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual(doc["asset"]["version"], "2.0")
            buffer = doc["buffers"][0]
            binary = base64.b64decode(buffer["uri"].split(",")[1], validate=True)
            self.assertEqual(len(binary), buffer["byteLength"])

        def read(index):
            accessor = doc["accessors"][index]
            view = doc["bufferViews"][accessor["bufferView"]]
            dtype = {5126: "<f4", 5125: "<u4"}[accessor["componentType"]]
            self.assertEqual(view["byteOffset"] % 4, 0)
            values = np.frombuffer(binary, dtype, count=view["byteLength"] // 4,
                                   offset=view["byteOffset"])
            return values.reshape(accessor["count"], -1)

        layers = doc["meshes"][0]["primitives"]
        self.assertEqual(len(layers), 3)
        for layer in layers:
            attrs = layer["attributes"]
            xyz, normals = read(attrs["POSITION"]), read(attrs["NORMAL"])
            self.assertLess(read(layer["indices"]).max(), len(xyz))
            self.assertLess(np.abs(xyz).max(), 0.03)  # metres
            np.testing.assert_allclose(np.linalg.norm(normals, axis=1), 1, atol=1e-6)
        top = layers[0]["attributes"]
        self.assertEqual(len(read(top["POSITION"])), report["vertices"])
        self.assertGreater(read(top["_SQUEEZE"]).max(), 0)
        self.assertGreater(read(top["_FILM_UM"]).min(), 0)


if __name__ == "__main__":
    unittest.main()
