# SPDX-License-Identifier: Apache-2.0
"""Indent a synthetic patch, hold the probe, then measure recovery for 1.25 s."""

import argparse
import csv
from pathlib import Path
from typing import NamedTuple

import numpy as np

from colon.mechanics.contact import build_patch
from colon.mechanics.memory import WallRecovery


class Sample(NamedTuple):
    time_s: float
    travel_mm: float
    force_n: float
    displacement_mm: float
    gap_mm: float
    fast: float
    slow: float
    recovery: float


def simulate(thickness=1.0, hz=480):
    """Return every step, including the unloaded initial condition at t = 0."""
    if not isinstance(hz, int) or hz < 4 or hz % 4:
        raise ValueError("Use a positive multiple of 4 Hz to align the trajectory knots")
    patch = build_patch([[0, 0, 0]], thickness=thickness)
    memory = WallRecovery(thickness)
    trace = [Sample(0, 0, 0, 0, 0, 0, 0, 0)]
    times = np.arange(1, 2*hz + 1) / hz
    travel = np.interp(times, [0, 0.25, 0.5, 0.75, 2], [0, 1, 1, -0.05, -0.05])
    for t, depth in zip(times, travel):
        result = patch.step(depth, 1 / hz)
        force = result.force_n[0]
        # The two creep branches are observed downstream of the contact
        # solve. Their dimensionless amplitudes do not change probe travel.
        drive = force / (force + 0.049)
        recovery = memory.step(drive, 1 / hz)[0]
        trace.append(Sample(t, depth, force, result.displacement_mm[0],
                            result.gap_mm[0], memory.fast[0], memory.slow[0], recovery))
    return trace


def write_csv(path, trace):
    """Save a machine-readable trace or selected reference samples."""
    with Path(path).open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(Sample._fields)
        for sample in trace:
            writer.writerow(format(value, ".12g") for value in sample)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--thickness", type=float, default=1.0, help="Relative patch thickness")
    parser.add_argument("--hz", type=int, choices=(240, 480, 960), default=480)
    parser.add_argument("--csv", type=Path, help="Save the full two-second trace to this path")
    args = parser.parse_args()
    if not np.isfinite(args.thickness) or args.thickness <= 0:
        parser.error("Relative thickness must be finite and positive")
    trace = simulate(args.thickness, args.hz)
    if args.csv is not None:
        write_csv(args.csv, trace)
    print(f"Relative thickness {args.thickness:g} at {args.hz} Hz")
    print("Time (s)   Travel (mm)   Force (N)   Displacement (mm)   Recovery")
    for s in trace[::args.hz // 4]:
        print(f"{s.time_s:8.2f}   {s.travel_mm:11.2f}   {s.force_n:9.6f}   "
              f"{s.displacement_mm:17.8f}   {s.recovery:8.6f}")


if __name__ == "__main__":
    main()
