# SPDX-License-Identifier: Apache-2.0
"""Recompute both normal loads from two recorded states of the grasper."""

from dataclasses import dataclass
import json
from pathlib import Path

import numpy as np

from endoluminal.mechanics.contact import ACTIVATION_MM, check_opening, evaluate_contacts


FIXTURE = Path(__file__).resolve().parents[1] / "fixtures" / "contact"
FRAMES = (23, 95)
JAWS = (203, 204)
COLUMNS = (
    "frame", "jaw_id", "track_id", "x_m", "y_m", "z_m",
    "unloaded_area_m2", "recorded_gap_m", "recorded_normal_load_N",
)


@dataclass(frozen=True)
class JawResult:
    frame: int
    jaw_id: int
    tracks: frozenset[int]
    area_mm2: float
    load_N: float
    max_gap_error_mm: float
    max_site_error_N: float
    total_error_N: float

    @property
    def mean_pressure_kPa(self) -> float:
        return 1_000 * self.load_N / self.area_mm2


def _read_sites(directory: Path) -> np.ndarray:
    sites = np.genfromtxt(
        directory / "sites.csv", delimiter=",", names=True, dtype=np.float64,
        comments=None, encoding="utf-8", ndmin=1,
    )
    if sites.dtype.names != COLUMNS or not all(np.isfinite(sites[c]).all() for c in COLUMNS):
        raise ValueError("Check the column names, units and finite values in sites.csv")
    if set(sites["frame"]) != set(FRAMES) or set(sites["jaw_id"]) != set(JAWS):
        raise ValueError("Expected frames 23 and 95 with jaw IDs 203 and 204")
    tracks = sites["track_id"]
    if np.any(tracks < 0) or np.any(tracks != np.floor(tracks)):
        raise ValueError("Track IDs must be nonnegative integers")
    return sites


def _check_jaw(frame: int, jaw_id: int, rows: np.ndarray, jaw: dict) -> JawResult:
    label = f"Frame {frame}, jaw {jaw_id}"
    if not len(rows) or len(rows) != jaw["site_count"]:
        raise ValueError(f"{label} has an unexpected number of contact sites")

    xyz_m = np.column_stack([rows[axis] for axis in ("x_m", "y_m", "z_m")])
    area_m2 = rows["unloaded_area_m2"]
    field = evaluate_contacts(xyz_m, area_m2, jaw_id, jaw["jaw_to_world"])
    if np.any(field.gap_mm >= ACTIVATION_MM):
        raise ValueError(f"{label} has inactive sites. Check coordinates in metres and jaw pose")

    # Compare to the independently recorded fields only after evaluating the law.
    area_mm2 = float(area_m2.sum()) * 1_000_000
    load_N = float(field.normal_load_N.sum())
    gap_error = float(np.max(np.abs(field.gap_mm - 1_000 * rows["recorded_gap_m"])))
    site_error = float(np.max(np.abs(field.normal_load_N - rows["recorded_normal_load_N"])))
    total_error = abs(load_N - jaw["normal_load_N"])
    if not abs(area_mm2 - 1_000_000 * jaw["unloaded_area_m2"]) < 1e-10:
        raise ValueError(f"{label} disagrees with the recorded unloaded area. Check m^2 units")
    if not gap_error < 1e-8:
        raise ValueError(f"{label} has a maximum gap error of {gap_error:.3e} mm")
    if not site_error < 1e-8 or not total_error < 1e-8:
        raise ValueError(f"{label} load errors in N, site {site_error:.3e}, total {total_error:.3e}")

    return JawResult(frame, jaw_id, frozenset(map(int, rows["track_id"])),
                     area_mm2, load_N, gap_error, site_error, total_error)


def replay(directory: Path = FIXTURE) -> list[JawResult]:
    """Validate each snapshot and return the four independently computed sums."""
    sites = _read_sites(directory)
    poses = json.loads((directory / "poses.json").read_text(encoding="utf-8"))
    if set(poses) != set(map(str, FRAMES)):
        raise ValueError("Expected one recorded pose pair per frame")
    results = []
    for frame in FRAMES:
        snapshot = poses[str(frame)]
        jaws = snapshot["jaws"]
        if set(jaws) != set(map(str, JAWS)):
            raise ValueError(f"Frame {frame} requires both jaw poses")
        check_opening(jaws["203"]["jaw_to_world"], jaws["204"]["jaw_to_world"],
                      snapshot["opening_rad"])
        rows = sites[sites["frame"] == frame]
        if len(np.unique(rows["track_id"])) != len(rows):
            raise ValueError(f"Duplicate material site in frame {frame}")
        for jaw_id in JAWS:
            group = rows[rows["jaw_id"] == jaw_id]
            results.append(_check_jaw(frame, jaw_id, group, jaws[str(jaw_id)]))
    return results


def main() -> None:
    results = replay()
    print("Frame   Jaw   Sites   Area (mm^2)   Mean pressure (kPa)   Load (mN)")
    for r in results:
        print(f"{r.frame:5}   {r.jaw_id:3}   {len(r.tracks):5}   {r.area_mm2:11.6f}"
              f"   {r.mean_pressure_kPa:19.3f}   {1_000 * r.load_N:9.6f}")
    print("\nMaterial sites loaded in both frames")
    for jaw_id in JAWS:
        first, last = (r.tracks for r in results if r.jaw_id == jaw_id)
        print(f"  Jaw {jaw_id}    {len(first & last)}")
    print("\nMaximum absolute errors against the recorded values")
    print(f"  Gap              {max(r.max_gap_error_mm for r in results):.3e} mm")
    print(f"  Site load        {max(r.max_site_error_N for r in results):.3e} N")
    print(f"  Jaw load         {max(r.total_error_N for r in results):.3e} N")


if __name__ == "__main__":
    main()
