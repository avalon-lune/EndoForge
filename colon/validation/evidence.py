# SPDX-License-Identifier: Apache-2.0
"""Recompute the published summaries, using only the Python standard library."""

from __future__ import annotations

import csv
import json
import math
from pathlib import Path
from statistics import mean, median


def _read(folder, name):
    with (folder / name).open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def _change(old, new):
    return (new / old - 1.0) * 100


def _check(test, message):
    if not test:
        raise ValueError(message)


def summarize(folder=None):
    root = Path(folder) if folder else Path(__file__).resolve().parents[1] / "notes"
    motions = _read(root, "contact-motion.csv")
    curves = _read(root, "fold-recovery.csv")
    wall = _read(root, "wall-pulls.csv")
    sensitivity = _read(root, "time-step.csv")
    section = json.loads((root / "jaw-sections.json").read_text(encoding="utf-8"))
    for group, keys in (
        (curves, ("residual_mm",)),
        (wall, ("threshold_mm", "local_p90_mm", "connected_area_mm2")),
        (sensitivity, ("peak_marker_distance_mm", "relative_l1_normal_impulse_difference")),
    ):
        for row in group:
            for key in keys:
                value = float(row[key])
                _check(math.isfinite(value) and value >= 0, f"Invalid measurement in {key}")
    for row in motions:
        for key in ("press_center_mm", "mapped_fold_rms_mm", "lower_tissue_rms_mm"):
            if row[key] != "":
                value = float(row[key])
                _check(math.isfinite(value) and value >= 0, f"Invalid measurement in {key}")
    report = {"motion": {}, "pulls": {}}
    for version in ("5.1", "6.0", "7.0"):
        def window(rows, frames):
            selected = [r for r in rows if r["version"] == version and int(r["frame"]) in frames]
            _check(sorted(int(r["frame"]) for r in selected) == list(frames),
                   f"Missing or repeated observation in revision {version}")
            return sorted(selected, key=lambda r: int(r["frame"]))

        grip = window(motions, range(172, 181))
        first, last = window(motions, (94, 95))
        trace = window(curves, range(184, 211))
        threshold = 0.1 * float(trace[0]["residual_mm"])
        crossing = next((int(r["frame"]) for r in trace
                         if float(r["residual_mm"]) <= threshold), None)
        _check(crossing is not None and threshold > 0, "No recovery crossing")
        report["motion"][version] = {
            "grasp_mm": mean(float(r["mapped_fold_rms_mm"]) for r in grip),
            "lower_mm": mean(float(r["lower_tissue_rms_mm"]) for r in grip),
            "indentation_step_mm": float(last["press_center_mm"]) - float(first["press_center_mm"]),
            "crossing_frame": crossing,
            "recovery_s": (crossing - 184) / 15,
        }
    for name in ("grasp_mm", "lower_mm"):
        report[name + "_change_pct"] = _change(report["motion"]["5.1"][name],
                                                  report["motion"]["7.0"][name])

    for pull, start in (("main", 317), ("oblique", 764)):
        data = {}
        cuts = set()
        for version in ("7.2", "7.2.1"):
            rows = [r for r in wall if r["pull"] == pull and r["release"] == version]
            _check(sorted(int(r["frame"]) for r in rows) == list(range(start, start + 5)),
                   f"Wrong five-frame window for {pull} in {version}")
            cuts.update(float(r["threshold_mm"]) for r in rows)
            data[version] = {key: median(float(r[key]) for r in rows)
                             for key in ("local_p90_mm", "connected_area_mm2")}
        _check(len(cuts) == 1 and math.isclose(min(cuts), 0.6 * data["7.2"]["local_p90_mm"]),
               "Changed the fixed baseline threshold")
        report["pulls"][pull] = {
            "cutoff_mm": min(cuts),
            "displacement_pct": _change(data["7.2"]["local_p90_mm"], data["7.2.1"]["local_p90_mm"]),
            "area_pct": _change(data["7.2"]["connected_area_mm2"], data["7.2.1"]["connected_area_mm2"]),
        }
    expected = {(site, action) for site in ("fold", "wall")
                for action in ("palpation", "primary", "secondary")}
    _check(len(sensitivity) == 6 and {(r["site"], r["action"]) for r in sensitivity} == expected,
           "Expected six distinct site and action pairs")
    report["peak_relative_impulse_difference"] = max(
        float(row["relative_l1_normal_impulse_difference"]) for row in sensitivity)
    report["peak_marker_mm"] = max(float(row["peak_marker_distance_mm"]) for row in sensitivity)
    frames = section["frames"]
    _check([f["frame"] for f in frames] == [364, 425, 498, 501], "Grasp sections out of order")
    for record in frames:
        _check(len(record["normal_N"]) == 2 and all(math.isfinite(x) and x >= 0 for x in record["normal_N"]),
               "Invalid sign for the normal load")
        _check(math.isclose(record["time_s"], record["frame"] / 15, abs_tol=0.0001),
               "Inconsistent section time")
        for key in ("fold", "jaw1", "jaw2"):
            _check(bool(record["curves"][key]), "Empty section")
            for points in record["curves"][key]:
                _check(len(points) >= 3 and all(math.isfinite(x) and math.isfinite(z)
                                               for x, z in points), "Invalid contour")
    report["normal_N"] = {f["frame"]: f["normal_N"] for f in frames}
    return report


if __name__ == "__main__":
    print(json.dumps(summarize(), indent=2, allow_nan=False))
