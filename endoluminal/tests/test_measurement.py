# SPDX-License-Identifier: Apache-2.0
"""Reference observations and failure cases for the stereo measurement example."""

import csv
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
import unittest

from endoluminal.measurement import load_frames, measure

FIXTURES = Path(__file__).resolve().parents[1] / "fixtures" / "measurement"


class MeasurementTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.frames = load_frames()
        cls.result = measure(cls.frames)

    def test_recording_clock_starts_at_zero(self):
        self.assertEqual(len(self.frames), 96)
        for k, frame in enumerate(self.frames):
            self.assertEqual((frame.number, frame.nominal_tick), (k, 16 * k))
            self.assertEqual(frame.time_s, k / 30)

    def test_left_axial_change_uses_unrounded_values(self):
        self.assertAlmostEqual(self.result.start_z_mm, 20.344521569150725, delta=1e-6)
        self.assertAlmostEqual(self.result.end_z_mm, 19.002605202855275, delta=1e-6)
        self.assertAlmostEqual(self.result.delta_z_mm, -1.341916366295451, delta=1e-6)
        self.assertEqual(f"{self.result.delta_z_mm:.6f}", "-1.341916")

    def test_stationary_pixel_and_tissue_follow_different_rays(self):
        ref = self.frames[23]
        self.assertEqual((int(ref.point_78778.left_u_px), int(ref.point_78778.left_v_px)),
                         (1160, 584))
        self.assertAlmostEqual(ref.pixel_z_m * 1000, 20.343108102679253, delta=1e-6)
        self.assertEqual(self.result.first_jaw_frame, 52)
        for k, frame in enumerate(self.frames):
            self.assertEqual(frame.pixel_object_id, 110 if k < 52 else 203)
            self.assertEqual(frame.point_78778.left.first_object_id, 110)
        for k, z_mm in [(51, 20.346593111753464), (52, 19.57656256854534),
                        (72, 18.649442121386528), (95, 18.649334087967873)]:
            self.assertAlmostEqual(self.frames[k].pixel_z_m * 1000, z_mm, delta=1e-6)

    def test_occluded_rows_retain_the_tissue_depth(self):
        self.assertEqual(self.result.first_left_visible_frame, 42)
        self.assertEqual(self.result.right_visible_frames, 96)
        for k, frame in enumerate(self.frames):
            point = frame.point_84100
            self.assertEqual(point.sample_index, 84100)
            self.assertEqual(point.left.visible, k >= 42)
            self.assertEqual(point.left.first_object_id, 203 if k < 42 else 110)
            self.assertTrue(point.right.visible)
            self.assertEqual(point.right.first_object_id, 110)
            if k < 42:
                self.assertLess(point.left.first_z_m, point.z_m)
                self.assertIsNone(point.stereo_z_m)
        point = self.frames[41].point_84100
        self.assertAlmostEqual(point.z_m * 1000, 20.669431267566033, delta=1e-6)
        self.assertAlmostEqual(point.left.first_z_m * 1000, 19.696225759895157, delta=1e-6)
        self.assertAlmostEqual(self.frames[42].point_84100.z_m * 1000, 20.6205738716, delta=1e-6)

    def test_disparity_recovers_depth_for_every_visible_pair(self):
        for k, frame in enumerate(self.frames):
            self.assertEqual(frame.point_78778.sample_index, 78778)
            points = [frame.point_78778]
            if k >= 42:
                points.append(frame.point_84100)
            for point in points:
                self.assertTrue(point.left.visible and point.right.visible)
                self.assertAlmostEqual(point.stereo_z_m, point.z_m, delta=1e-9)

    def test_events_are_measured_from_the_records(self):
        frames = self.frames.copy()
        point = frames[41].point_84100
        frames[41] = frames[41]._replace(point_84100=point._replace(left=point.right))
        frames[51] = frames[51]._replace(pixel_object_id=203)
        result = measure(frames)
        self.assertEqual((result.first_left_visible_frame, result.first_jaw_frame), (41, 51))

    def test_repeated_pixel_switch_is_rejected(self):
        frames = self.frames.copy()
        frames[53] = frames[53]._replace(pixel_object_id=110)
        with self.assertRaises(ValueError):
            measure(frames)


class InvalidInputTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.directory = Path(folder.name)
        for path in FIXTURES.glob("*.csv"):
            copyfile(path, self.directory / path.name)

    def edit(self, name, changes):
        """Mutate fresh copies of selected cells, leaving all source tables intact."""
        with (FIXTURES / name).open(encoding="utf-8", newline="") as stream:
            rows = list(csv.reader(stream))
        for k, field, value in changes:
            rows[k + 1][rows[0].index(field)] = value
        with (self.directory / name).open("w", encoding="utf-8", newline="") as stream:
            csv.writer(stream).writerows(rows)

    def test_one_second_preroll_is_not_an_exposure_offset(self):
        for path in FIXTURES.glob("*.csv"):
            self.edit(path.name, [(k, "time_s", 1 + k / 30) for k in range(96)])
        with self.assertRaisesRegex(ValueError, "exposure time"):
            load_frames(self.directory)

    def test_accepted_step_is_not_a_recording_tick(self):
        self.edit("pixel_1160_584.csv", [(k, "nominal_tick", 480 + 16 * k) for k in range(96)])
        with self.assertRaisesRegex(ValueError, "recording tick"):
            load_frames(self.directory)

    def test_misaligned_frames_and_unknown_objects(self):
        for field, value in [("frame", 51), ("time_s", 51 / 30), ("first_object_id", 204),
                             ("first_z_m", "NaN"), ("first_z_m", 19.57656)]:
            with self.subTest(field=field, value=value):
                self.edit("pixel_1160_584.csv", [(52, field, value)])
                with self.assertRaises(ValueError):
                    load_frames(self.directory)

    def test_swapped_eyes_and_wrong_disparity(self):
        point = load_frames()[41].point_78778
        self.edit("track_78778.csv", [(41, "left_u_px", point.right_u_px),
                                      (41, "right_u_px", point.left_u_px)])
        with self.assertRaisesRegex(ValueError, "eye order"):
            load_frames(self.directory)
        self.edit("track_78778.csv", [(41, "right_u_px", point.right_u_px - 1)])
        with self.assertRaisesRegex(ValueError, "Disparity"):
            load_frames(self.directory)

    def test_occluder_on_the_wrong_side(self):
        self.edit("track_84100.csv", [(41, "right_visible", "False"),
                                      (41, "right_first_object_id", 203),
                                      (41, "right_first_z_m", 0.019)])
        with self.assertRaisesRegex(ValueError, "left view of sample 84100"):
            load_frames(self.directory)

    def test_wrong_ids_labels_units_and_missing_values(self):
        for field, value in [("sample_index", 78778), ("left_visible", "True"),
                             ("right_visible", "False"), ("left_visible", ""),
                             ("left_first_object_id", 110), ("right_first_object_id", 203),
                             ("left_first_z_m", 0.022), ("left_first_z_m", "inf"),
                             ("left_z_m", 20.669431), ("left_z_m", ""),
                             ("left_v_px", "NaN"), ("right_first_z_m", 0.021)]:
            with self.subTest(field=field, value=value):
                self.edit("track_84100.csv", [(41, field, value)])
                with self.assertRaises(ValueError):
                    load_frames(self.directory)

    def test_damaged_tables(self):
        path = self.directory / "track_78778.csv"
        rows = path.read_text(encoding="utf-8").splitlines()
        for damaged in [rows[:-1], [rows[0] + ",left_z_m", *rows[1:]],
                        [*rows[:-1], rows[-1] + ",extra"], [rows[0], '"unfinished']]:
            with self.subTest(last_row=damaged[-1][:12]):
                path.write_text("\n".join(damaged) + "\n", encoding="utf-8")
                with self.assertRaises(ValueError):
                    load_frames(self.directory)
