# SPDX-License-Identifier: Apache-2.0
"""Small analytic tests for the standalone two-exposure reader."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase

import numpy as np

from endoluminal.reader.portable import FILES, bind, classify, first_hit, inspect, project, validate_inputs


class GeometryTests(TestCase):
    def setUp(self):
        self.triangle = np.array(((-1., -1., 3.), (1., -1., 3.), (0., 1., 3.)))
        self.faces = np.array([[0, 1, 2]])
        self.q = np.array([[0.2, 0.1, 0.7]])

    def test_weights_reconstruct_position(self):
        row = bind(self.triangle, self.faces, self.faces, np.array([0]), self.q)
        np.testing.assert_allclose(row, [[-0.1, 0.4, 3.0]])

    def test_bad_weights_negative_indices_and_wrong_triangle(self):
        for indices, face, weights in (
            (self.faces, 0, self.q * 0.5),
            (self.faces, 0, np.array([[-0.1, 0.5, 0.6]])),
            (self.faces, 0, self.q * np.nan),
            (self.faces, -1, self.q),
            (self.faces[:, ::-1], 0, self.q),
        ):
            with self.assertRaises(ValueError):
                bind(self.triangle, self.faces, indices, np.array([face]), weights)

    def test_axial_intersection_not_euclidean_range(self):
        triangles = np.array([self.triangle, (self.triangle - (0, 0, 1))[::-1]])
        origin, ray = np.zeros(3), np.array([0.1, 0., 1.])
        self.assertEqual(first_hit(origin, ray, triangles, 0.1), (1, 2.0))
        self.assertEqual(first_hit(origin, ray, triangles, 2.1), (0, 3.0))
        self.assertIsNone(first_hit(origin, -ray, triangles, 0.0))
        self.assertIsNone(first_hit(origin, np.array([1, 0, 0]), triangles, 0.0))

    def test_same_object_can_block_itself(self):
        self.assertEqual(classify(25716, 24687, 110), 3)
        self.assertEqual(classify(25716, 25716, 110), 1)
        self.assertEqual(classify(25716, 65000, 203), 2)

    def test_wrong_types_and_nonfinite_geometry(self):
        face_id = np.array([0])
        for v, ids, weights in (
            (self.triangle * np.nan, face_id, self.q),
            (self.triangle, face_id.astype(float), self.q),
            (self.triangle, face_id, self.q.astype(complex)),
        ):
            with self.assertRaises(ValueError):
                bind(v, self.faces, self.faces, ids, weights)
        for wrong in (True, 1.5):
            with self.assertRaises(ValueError):
                inspect(Path("."), 23, wrong)

    def test_sensor_edges_and_near_clip(self):
        points = np.array([[0, 0, 0], [0, 0, 1], [2, 1, 1], [3, 0, 1],
                           [-1, 0, 1], [1, 2, 1], [0, 0, 0.1]])
        with np.errstate(divide="raise", invalid="raise"):
            _, mask = project(points, np.eye(3), [3, 2], 0.1)
        self.assertEqual(mask.tolist(), [False, True, True, False, False, False, False])

    def test_missing_or_modified_files_fail_before_loading(self):
        with TemporaryDirectory() as name:
            root = Path(name)
            with self.assertRaisesRegex(ValueError, "Missing"):
                validate_inputs(root)
            path = root / next(iter(FILES))
            path.parent.mkdir(parents=True)
            path.write_bytes(b"wrong data")
            with self.assertRaisesRegex(ValueError, "differs"):
                validate_inputs(root)
            with self.assertRaisesRegex(ValueError, "23 and 95"):
                inspect(root, 24, 78778)
