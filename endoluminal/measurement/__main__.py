# SPDX-License-Identifier: Apache-2.0
"""Compare a moving tissue point with a fixed pixel and inspect stereo visibility."""

import argparse

from . import load_frames, measure


def show_frame(frame):
    print(f"\nFrame {frame.number} at {frame.time_s:.6f} s, tick {frame.nominal_tick}")
    print("Sample   Tissue Z (mm)   Stereo Z (mm)   Left hit (ID, mm)   Right hit (ID, mm)")
    for point in (frame.point_78778, frame.point_84100):
        z = point.stereo_z_m
        stereo = "unavailable" if z is None else f"{1000 * z:.6f}"
        print(f"{point.sample_index:6}   {1000 * point.z_m:13.6f}   {stereo:>13}   "
              f"{point.left.first_object_id:3}   {1000 * point.left.first_z_m:11.6f}   "
              f"{point.right.first_object_id:3}   {1000 * point.right.first_z_m:11.6f}")
    print(f"Left pixel (1160, 584) hits {frame.pixel_object_id} at {1000 * frame.pixel_z_m:.6f} mm")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frame", type=int, help="inspect a frame from 0 to 95")
    args = parser.parse_args()
    if args.frame is not None and not 0 <= args.frame <= 95:
        parser.error("--frame must be between 0 and 95")
    try:
        frames = load_frames()
        result = measure(frames)
    except OSError as exc:
        parser.error(f"Cannot read measurement files. {exc.strerror}")
    except ValueError as exc:
        parser.error(str(exc))
    print("78778 left axial depth at frames 23 and 95  "
          f"{result.start_z_mm:.6f} mm and {result.end_z_mm:.6f} mm")
    print(f"Signed change                               {result.delta_z_mm:+.6f} mm")
    print(f"Left pixel (1160, 584) first hits jaw 203   frame {result.first_jaw_frame}")
    print(f"84100 first visible in the left eye         frame {result.first_left_visible_frame}")
    print(f"84100 visible in the right eye              {result.right_visible_frames}/{len(frames)} frames")
    if args.frame is not None:
        show_frame(frames[args.frame])


if __name__ == "__main__":
    main()
