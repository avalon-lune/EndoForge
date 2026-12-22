# SPDX-License-Identifier: Apache-2.0
"""Recompute the tenth loading branch of the synthetic P1 compression test."""

import argparse
import csv
from pathlib import Path

import numpy as np

from endoluminal.mechanics.coupon import CompressionCurve, simulate


REFERENCE = Path(__file__).resolve().parents[1] / "fixtures" / "coupon" / "reference.csv"
RATES = (0.01, 1.0)
FIELDS = ("rate_per_s", "compression", "engineering_stress_kPa", "min_J", "max_J")


def _rows(curve):
    j = curve.volume_ratios
    return np.column_stack((
        np.full_like(curve.compression, curve.rate_per_s),
        curve.compression, curve.stress_kpa, j.min(axis=1), j.max(axis=1),
    ))


def verify(curve: CompressionCurve) -> float:
    """Check every recorded point and return the maximum stress error in kPa."""
    if curve.rate_per_s not in RATES:
        raise ValueError("No reference curve exists for this rate")
    with REFERENCE.open(encoding="utf-8", newline="") as stream:
        if tuple(next(csv.reader(stream), ())) != FIELDS:
            raise ValueError("Unexpected reference columns or units")
        table = np.loadtxt(stream, delimiter=",", ndmin=2)
    if table.shape != (482, 5):
        raise ValueError("Expected two 241-point reference curves")
    expected = table[table[:, 0] == curve.rate_per_s]
    actual = _rows(curve)
    if expected.shape != (241, 5) or actual.shape != expected.shape:
        raise ValueError("Expected 241 points at the requested rate")
    if not np.isfinite(actual).all() or not np.isfinite(expected).all():
        raise ValueError("Curve contains a nonfinite sample")
    if not np.isfinite(curve.min_j_all_steps) or curve.min_j_all_steps <= 0:
        raise ValueError("Volume must remain positive throughout conditioning and loading")

    error = np.abs(actual - expected)
    for column, tolerance in enumerate((0.0, 1e-12, 1e-7, 1e-9, 1e-9)):
        index = int(error[:, column].argmax())
        if error[index, column] > tolerance:
            raise ValueError(
                f"{FIELDS[column]} differs at point {index} by {error[index, column]:.3g} "
                f"(absolute tolerance {tolerance:g})"
            )
    return float(error[:, 2].max())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rate", type=float, help="strain rate in s^-1 (default runs both rates)")
    parser.add_argument("--csv", type=Path, help="write calculated curves to a new CSV file")
    args = parser.parse_args()
    rates = RATES if args.rate is None else [args.rate]
    curves = []
    try:
        for rate in rates:
            curve = simulate(rate)
            if rate in RATES:
                error = verify(curve)
                status = f"241 points verified, max stress error {error:.3g} kPa"
            else:
                status = "exploratory rate without a reference curve"
            print(
                f"{rate:g} s^-1 | cycle 10 at 60% compression | {curve.stress_kpa[-1]:.6f} kPa "
                f"| minimum J over all steps {curve.min_j_all_steps:.6f} | {status}"
            )
            curves.append(curve)

        if args.csv is not None:
            with args.csv.open("x", encoding="utf-8", newline="") as stream:
                writer = csv.writer(stream, lineterminator="\n")
                writer.writerow(FIELDS)
                for curve in curves:
                    writer.writerows(_rows(curve))
    except (ArithmeticError, ValueError, OSError, np.linalg.LinAlgError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
