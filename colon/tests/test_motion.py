# SPDX-License-Identifier: Apache-2.0
"""Rigid motion, material connectivity and the published numerical summaries."""
import unittest
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

import numpy as np

from colon.validation.evidence import summarize
from colon.validation.motion import WallStudy, fit_rigid, shape_residual


def sample_wall():
    x, y = np.meshgrid(np.arange(-24, 25), np.arange(-24, 25))
    xyz = np.column_stack((x.ravel(), y.ravel(), (0.004 * y**2).ravel()))
    ids = np.arange(x.size).reshape(x.shape)[:-1, :-1].ravel()
    cells = np.vstack((ids[:, None] + [0, 1, 50], ids[:, None] + [0, 50, 49]))
    return xyz, cells


class SurfaceChecks(unittest.TestCase):
    def setUp(self):
        self.v, self.f = sample_wall()
        self.m = WallStudy(self.v, self.f, [0, 0, 0])

    def test_rigid_motion_has_no_local_area(self):
        moved = self.v[:, [1, 2, 0]] + [34, 8, 13]
        z = self.m.measure(self.v, moved, 0)
        self.assertLess(z.p90_mm, 1e-10)
        self.assertEqual(z.connected_area_mm2, 0)
        self.assertLess(shape_residual(self.v, moved, self.f), 1e-10)

    def test_reflection_cannot_be_fitted_as_rotation(self):
        q, _ = fit_rigid(self.v, -self.v, np.ones(len(self.v)))
        self.assertAlmostEqual(np.linalg.det(q), 1)
        self.assertGreater(shape_residual(self.v, -self.v, self.f), 0.1)

    def test_disconnected_layer_is_excluded(self):
        radius = np.linalg.norm(self.v[:, :2], axis=1)
        lifted = self.v.copy()
        lifted[:, 2] += 4 * np.maximum(0, 1 - (radius / 8)**2)**2
        flat = self.m.measure(self.v, lifted, 0.4)
        self.assertGreater(flat.p90_mm, 3.5)
        self.assertGreater(flat.connected_area_mm2, 60)
        upper = self.v + [0, 0, 3]
        both = np.vstack((self.v, upper))
        layers = np.vstack((self.f, self.f + len(self.v)))
        model = WallStudy(both, layers, [0, 0, 0])
        moved = np.vstack((lifted, lifted + [0, 0, 3]))
        after = model.measure(both, moved, 0.4)
        self.assertAlmostEqual(after.connected_area_mm2, flat.connected_area_mm2)
        self.assertFalse(after.included[len(self.f):].any())
        self.assertEqual(model.measure(both, moved, 5).connected_area_mm2, 0)

    def test_neighbor_slides_but_wall_stays_still(self):
        both = np.vstack((self.v, self.v + [0, 0, 3]))
        layers = np.vstack((self.f, self.f + len(self.v)))
        model = WallStudy(both, layers, [0, 0, 0])
        moved = both.copy()
        moved[len(self.v):, 0] += 10
        result = model.measure(both, moved, 0)
        self.assertLess(result.p90_mm, 1e-10)
        self.assertEqual(result.connected_area_mm2, 0)
        self.assertEqual(model.target.sum(), len(self.f))

    def test_bad_connectivity_rejected(self):
        with self.assertRaises(ValueError):
            WallStudy(self.v, np.vstack((self.f, self.f[1])), [0, 0, 0])
        with self.assertRaises(ValueError):
            self.m.measure(self.v, self.v[:-1], 1.0)
        with self.assertRaises(ValueError):
            fit_rigid(np.zeros((4, 3)), np.zeros((4, 3)), np.ones(4))


class PublishedResults(unittest.TestCase):
    def test_corrupt_time_step_input(self):
        with TemporaryDirectory() as temp:
            folder = Path(temp)
            notes = Path(__file__).resolve().parents[1] / "notes"
            for f in list(notes.glob("*.csv")) + list(notes.glob("*.json")):
                shutil.copyfile(f, folder / f.name)
            path = folder / "time-step.csv"
            lines = path.read_text().splitlines()
            for line in (lines[2], lines[1].rsplit(",", 1)[0] + ",NaN"):
                path.write_text("\n".join([lines[0], line] + lines[2:]), encoding="ascii")
                with self.assertRaises(ValueError):
                    summarize(folder)

    def test_headline_numbers(self):
        r = summarize()
        self.assertAlmostEqual(r["lower_mm_change_pct"], -28.10, places=2)
        self.assertAlmostEqual(r["grasp_mm_change_pct"], -1.07, places=2)
        self.assertEqual([v["crossing_frame"] for v in r["motion"].values()], [196, 198, 200])
        for m, delta in zip(r["motion"].values(), (0.790, -0.163, -0.254)):
            self.assertAlmostEqual(m["indentation_step_mm"], delta, places=3)
        for pull, motion, area in (("main", 44.56, 91.22), ("oblique", 45.96, 45.92)):
            self.assertAlmostEqual(r["pulls"][pull]["displacement_pct"], motion, places=2)
            self.assertAlmostEqual(r["pulls"][pull]["area_pct"], area, places=2)
        self.assertEqual(r["normal_N"][501], [0, 0])
        self.assertEqual([round(x, 3) for x in r["normal_N"][425]], [0.220, 0.386])
        self.assertAlmostEqual(r["peak_marker_mm"], 0.1358, places=4)


if __name__ == "__main__":
    unittest.main()
