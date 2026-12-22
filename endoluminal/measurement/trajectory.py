# SPDX-License-Identifier: Apache-2.0
"""Read the recorded stereo observations and measure two distinct transitions."""

import csv
from math import isclose
from pathlib import Path
from typing import NamedTuple, Sequence

FIXTURES = Path(__file__).resolve().parents[1] / "fixtures" / "measurement"
FRAME_COUNT = 96
FPS = 30
TICKS_PER_FRAME = 16
FOCAL_PX = 1226.4993769248488
BASELINE_M = 0.005
MUCOSA = 110
JAW = 203
POINT_FIELDS = (
    "sample_index", "left_u_px", "right_u_px", "left_v_px", "left_z_m",
    "left_visible", "left_first_object_id", "left_first_z_m",
    "right_visible", "right_first_object_id", "right_first_z_m",
)
PIXEL_FIELDS = ("nominal_tick", "first_object_id", "first_z_m")


class Sightline(NamedTuple):
    visible: bool
    first_object_id: int
    first_z_m: float


class Point(NamedTuple):
    sample_index: int
    left_u_px: float
    right_u_px: float
    left_v_px: float
    z_m: float
    left: Sightline
    right: Sightline

    @property
    def stereo_z_m(self) -> float | None:
        """Estimate Z from disparity only when the point is visible in both eyes."""
        if not (self.left.visible and self.right.visible):
            return None
        return FOCAL_PX * BASELINE_M / (self.left_u_px - self.right_u_px)


class Frame(NamedTuple):
    number: int
    time_s: float
    nominal_tick: int
    point_78778: Point
    point_84100: Point
    pixel_object_id: int
    pixel_z_m: float


class Result(NamedTuple):
    start_z_mm: float
    end_z_mm: float
    delta_z_mm: float
    first_jaw_frame: int
    first_left_visible_frame: int
    right_visible_frames: int


def _read(path, fields):
    """Check each clock independently so a common time shift also fails."""
    columns = ("frame", "time_s", *fields)
    with path.open(encoding="utf-8", newline="") as stream:
        reader = csv.reader(stream, strict=True)
        try:
            if tuple(next(reader, ())) != columns:
                raise ValueError(f"{path.name} has unexpected columns")
            rows = []
            for k, cells in enumerate(reader):
                if len(cells) != len(columns) or cells[0] != str(k):
                    raise ValueError(f"{path.name} expected a complete row for frame {k}")
                if not isclose(float(cells[1]), k / FPS, abs_tol=1e-12, rel_tol=0):
                    raise ValueError(f"{path.name} has an incorrect exposure time at frame {k}")
                rows.append(dict(zip(columns, cells)))
        except csv.Error as exc:
            raise ValueError(f"Malformed CSV in {path.name} on line {reader.line_num}") from exc
    if len(rows) != FRAME_COUNT:
        raise ValueError(f"{path.name} requires {FRAME_COUNT} frames")
    return rows


def _depth(value):
    # Broad unit check for the selected near-field measurements.
    z_m = float(value)
    if not 0.001 <= z_m <= 0.1:
        raise ValueError("Expected an axial depth in metres between 0.001 and 0.1")
    return z_m


def _sightline(row, eye, z_m):
    flag = row[f"{eye}_visible"]
    obj = int(row[f"{eye}_first_object_id"])
    front = _depth(row[f"{eye}_first_z_m"])
    # These two samples encounter only their own surface or jaw 203.
    if flag == "True" and obj == MUCOSA and abs(front - z_m) <= 1e-9:
        return Sightline(True, obj, front)
    if flag == "False" and obj == JAW and front < z_m:
        return Sightline(False, obj, front)
    raise ValueError(f"Inconsistent {eye} visibility, first object or depth")


def _point(row, sample):
    if row["sample_index"] != str(sample):
        raise ValueError(f"Expected sample {sample}")
    left_u = float(row["left_u_px"])
    right_u = float(row["right_u_px"])
    v = float(row["left_v_px"])
    z_m = _depth(row["left_z_m"])
    if not (0 <= right_u < left_u < 1920 and 0 <= v < 1080):
        raise ValueError("Check image bounds and left/right eye order")
    # Even an occluded point has a known geometric projection in this simulation.
    if abs((left_u - right_u) - FOCAL_PX * BASELINE_M / z_m) > 1e-9:
        raise ValueError("Disparity disagrees with the recorded axial depth")
    return Point(sample, left_u, right_u, v, z_m,
                 _sightline(row, "left", z_m), _sightline(row, "right", z_m))


def load_frames(directory: Path | str = FIXTURES) -> list[Frame]:
    """Join the two tracks and the fixed left ray on the recording clock."""
    directory = Path(directory)
    a = _read(directory / "track_78778.csv", POINT_FIELDS)
    b = _read(directory / "track_84100.csv", POINT_FIELDS)
    pixels = _read(directory / "pixel_1160_584.csv", PIXEL_FIELDS)
    frames = []
    for k, pixel in enumerate(pixels):
        if pixel["nominal_tick"] != str(k * TICKS_PER_FRAME):
            raise ValueError(f"Incorrect recording tick at frame {k}")
        try:
            obj = int(pixel["first_object_id"])
            if obj not in (MUCOSA, JAW):
                raise ValueError("Unexpected fixed-pixel object")
            track = _point(a[k], 78778)
            target = _point(b[k], 84100)
            if not (track.left.visible and track.right.visible and target.right.visible):
                raise ValueError("Only the left view of sample 84100 can be occluded here")
            frames.append(Frame(k, float(pixel["time_s"]), int(pixel["nominal_tick"]),
                                track, target, obj, _depth(pixel["first_z_m"])))
        except ValueError as exc:
            raise ValueError(f"Invalid measurement at frame {k}. {exc}") from exc
    ref = frames[23].point_78778
    if (int(ref.left_u_px), int(ref.left_v_px)) != (1160, 584):
        raise ValueError("Sample 78778 must project inside the fixed pixel at frame 23")
    return frames


def _transition(flags, event):
    """Find one false-to-true transition, including both sides of the event."""
    if flags[0] or not flags[-1]:
        raise ValueError(f"Missing transition for {event}")
    first = flags.index(True)
    if not all(flags[first:]):
        raise ValueError(f"Repeated transition for {event}")
    return first


def measure(frames: Sequence[Frame]) -> Result:
    """Compare axial Z at frames 23 and 95, then locate the two image events."""
    if len(frames) != FRAME_COUNT or any(f.number != k for k, f in enumerate(frames)):
        raise ValueError("Expected frames 0 through 95 in order")
    start = frames[23].point_78778.z_m
    end = frames[95].point_78778.z_m
    jaw = _transition([f.pixel_object_id == JAW for f in frames], "fixed pixel")
    visible = _transition([f.point_84100.left.visible for f in frames], "left visibility")
    right_count = sum(f.point_84100.right.visible for f in frames)
    return Result(1000 * start, 1000 * end, 1000 * (end - start), jaw, visible, right_count)
