# SPDX-License-Identifier: Apache-2.0
"""Analytic checks of the pad law and independent checks of the recorded states."""

import csv
import json
import math
from pathlib import Path
import tempfile
import unittest

import numpy as np

from endoluminal.examples.replay_contact import FIXTURE, replay
from endoluminal.mechanics.contact import (
    check_opening,
    evaluate_contacts,
    pad_gap_mm,
    pressure_N_mm2,
    rounded_gap_mm,
)


class PadGeometry(unittest.TestCase):
    def test_signed_distances_to_faces_edges_and_corners(self):
        # The last three points all lie 0.35 mm from the cuboid core.
        offset = 0.35 / 3
        points = np.array([
            [0, 0, 0],
            [0.08, 0.48, 0.68],
            [0.39, 0, 0],
            [0.43, 0, 0],
            [0.08 + 0.21, 0.48 + 0.28, 0],
            [0.08 + offset, 0.48 + 2 * offset, 0.68 + 2 * offset],
        ])
        expected = [-0.39, -0.31, 0, 0.04, 0.04, 0.04]
        for sign in (1, -1):
            np.testing.assert_allclose(rounded_gap_mm(sign * points), expected, rtol=0, atol=1e-15)

    def test_pressure_activation_and_lower_cutoff(self):
        p = pressure_N_mm2([0.01575, 0.0315, 0.063, 0.2])
        np.testing.assert_allclose(p, [0.3969, 0.1323, 0, 0], rtol=0, atol=1e-15)
        self.assertGreater(pressure_N_mm2([0.00015])[0], 0)
        for gap in (-0.1, 0, 0.000149, np.nan, np.inf):
            with self.subTest(gap=gap), self.assertRaises(ValueError):
                pressure_N_mm2([gap])

    def test_mirrored_pads_in_a_rotated_world(self):
        # An outward step from the medial edge of either core along its face normal.
        pose = np.array([[0, -1, 0, 0.01], [1, 0, 0, 0.02], [0, 0, 1, 0.03], [0, 0, 0, 1]])
        theta = math.radians(11)
        for jaw, side in [(203, 1), (204, -1)]:
            edge = np.array([side * 0.355, 0, 6.33])
            normal = np.array([-side * math.cos(theta), 0, -math.sin(theta)])
            points_mm = edge + np.array([[0.3415], [0.4100]]) * normal
            world_m = (points_mm / 1000) @ pose[:3, :3].T + pose[:3, 3]
            field = evaluate_contacts(world_m, [2.5e-9, 2.5e-9], jaw, pose)
            np.testing.assert_allclose(field.gap_mm, [0.0315, 0.10], rtol=0, atol=1e-13)
            np.testing.assert_allclose(field.normal_load_N, [0.00033075, 0], rtol=0, atol=1e-15)
            np.testing.assert_allclose(
                pad_gap_mm(points_mm / 1000, jaw, np.eye(4)), field.gap_mm, rtol=0, atol=1e-13
            )

    def test_invalid_rotations_and_inconsistent_hinge(self):
        for row, column, value in ((0, 0, -1), (0, 1, 0.2), (3, 0, 1), (1, 3, np.nan)):
            matrix = np.eye(4)
            matrix[row, column] = value
            with self.subTest(matrix=matrix), self.assertRaises(ValueError):
                check_opening(np.eye(4), matrix, 0)
        moved = np.eye(4)
        moved[0, 3] = 0.001
        with self.assertRaisesRegex(ValueError, "hinge"):
            check_opening(np.eye(4), moved, 0)

    def test_invalid_samples_and_areas(self):
        with self.assertRaisesRegex(ValueError, "jaw ID"):
            pad_gap_mm([[0, 0, 0]], 201, np.eye(4))
        for points in ([[1, 2]], [0, 0, 0], [[0, 0, np.nan]]):
            with self.assertRaises(ValueError):
                pad_gap_mm(points, 203, np.eye(4))
        for areas in ([0], [-1], [np.inf], [1, 2], [[1]]):
            with self.assertRaises(ValueError):
                evaluate_contacts([[0, 0, 0]], areas, 203, np.eye(4))


class RecordedContacts(unittest.TestCase):
    def test_independent_counts_loads_and_overlap(self):
        results = replay()
        self.assertEqual([(r.frame, r.jaw_id, len(r.tracks)) for r in results], [
            (23, 203, 149), (23, 204, 303), (95, 203, 132), (95, 204, 276)
        ])
        np.testing.assert_allclose(
            [r.load_N for r in results],
            [0.03367769689698379, 0.03368001520794249, 0.036092218253508127, 0.03564536322630356],
            rtol=0, atol=1e-11,
        )
        np.testing.assert_allclose(
            [r.mean_pressure_kPa for r in results],
            [33.45259605, 28.02824461, 39.22618371, 29.08803943], rtol=0, atol=1e-8,
        )
        self.assertEqual(len(results[0].tracks & results[2].tracks), 67)
        self.assertEqual(len(results[1].tracks & results[3].tracks), 157)
        for result in results:
            self.assertLess(result.max_gap_error_mm, 1e-8)
            self.assertLess(result.max_site_error_N, 1e-8)
            self.assertLess(result.total_error_N, 1e-8)

    def test_reversed_poses_and_half_angle(self):
        snapshot = json.loads((FIXTURE / "poses.json").read_text(encoding="utf-8"))["23"]
        plus, minus = [snapshot["jaws"][j]["jaw_to_world"] for j in ("203", "204")]
        angle = snapshot["opening_rad"]
        for a, b, observed in ((minus, plus, angle), (plus, minus, angle / 2)):
            with self.assertRaisesRegex(ValueError, "opening"):
                check_opening(a, b, observed)

    def test_shifted_pair_and_corrupt_jaw_total(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            (directory / "sites.csv").write_bytes((FIXTURE / "sites.csv").read_bytes())
            for change, reason in [("shift", "gap error"), ("load", "load errors")]:
                with self.subTest(change=change):
                    poses = json.loads((FIXTURE / "poses.json").read_text(encoding="utf-8"))
                    jaws = poses["23"]["jaws"]
                    if change == "shift":
                        # A common translation preserves the hinge and the opening.
                        for jaw in jaws.values():
                            jaw["jaw_to_world"][0][3] += 1e-8
                    else:
                        jaws["204"]["normal_load_N"] += 1e-5
                    (directory / "poses.json").write_text(json.dumps(poses), encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, reason):
                        replay(directory)

    def test_corrupt_sites_and_units(self):
        with (FIXTURE / "sites.csv").open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        bad_values = [
            ("x_m", float(rows[0]["x_m"]) * 1000, "metres"),
            ("unloaded_area_m2", float(rows[0]["unloaded_area_m2"]) * 1e6, "area"),
            ("track_id", rows[1]["track_id"], "Duplicate"),
            ("jaw_id", 204, "number"),
            ("recorded_gap_m", 0, "gap error"),
            ("recorded_normal_load_N", 0, "load errors"),
            ("z_m", "nan", "finite"),
        ]
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            (directory / "poses.json").write_bytes((FIXTURE / "poses.json").read_bytes())
            for field, wrong, reason in bad_values:
                with self.subTest(field=field):
                    altered = [dict(rows[0], **{field: wrong}), *rows[1:]]
                    with (directory / "sites.csv").open("w", newline="", encoding="utf-8") as out:
                        writer = csv.DictWriter(out, fieldnames=list(rows[0]))
                        writer.writeheader()
                        writer.writerows(altered)
                    with self.assertRaisesRegex(ValueError, reason):
                        replay(directory)
