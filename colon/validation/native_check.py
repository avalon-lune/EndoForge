# SPDX-License-Identifier: Apache-2.0
"""Compare a C++ active-set solution to projected iterations in NumPy."""

import argparse
from pathlib import Path
import subprocess

import numpy as np

from colon.mechanics.contact import build_patch


def run(binary, hz):
    patch = build_patch([[-1.6, 0, 0], [1.6, 0, 0]], thickness=0.9)
    dt, tool = 1 / hz, 0.055
    header = [*patch.compliance[0], patch.compliance[1, 1], patch.retardation_s, tool, dt]
    # Asynchronous loading exercises each of the four active sets.
    knots = [0, .125, .25, .375, .5, .625, .75, 1]
    time = np.arange(hz + 1) * dt
    travel = np.column_stack((
        np.interp(time, knots, [0, .8, .9, 1, .65, -.3, -.2, 0]),
        np.interp(time, knots, [0, -.1, .7, 1, 1.1, .95, -.3, 0]),
    ))
    payload = "".join(" ".join(format(x, ".17g") for x in row) + "\n" for row in (header, *travel))
    result = subprocess.run([str(Path(binary).resolve(strict=True))], input=payload, text=True,
                            capture_output=True, timeout=30, check=True)
    native = np.array([[float(x) for x in row.split()] for row in result.stdout.splitlines()])
    history = [patch.step(t, dt, tool_mm_n=tool, tolerance_mm=1e-12) for t in travel]
    python = np.array([np.concatenate((s.force_n, s.displacement_mm, s.gap_mm)) for s in history])
    np.testing.assert_allclose(python, native, atol=5e-10, rtol=0)
    active = set(map(tuple, native[:, :2] > 1e-9))
    if len(active) != 4:
        raise ArithmeticError("Some active sets were never exercised")
    peaks = np.max(np.abs(native - python), axis=0).reshape(3, 2).max(axis=1)
    print(f"{hz} Hz | {len(time)} states | peak differences "
          f"{peaks[0]:.3g} N force, {peaks[1]:.3g} mm motion, {peaks[2]:.3g} mm gap")
    return peaks


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, help="Compiled two_site executable")
    args = parser.parse_args()
    # The outer product of (0.1, 0.5) can have a tiny negative determinant
    # in floating point. A genuinely indefinite matrix must still fail.
    for off, valid in (("0.05", True), ("0.055", False)):
        probe = subprocess.run([str(args.executable.resolve(strict=True))],
                               input=f"0.01 {off} 0.25 0.065 0.055 0.00208333333333333\n0.1 0.1\n",
                               text=True, capture_output=True, timeout=10)
        if (probe.returncode == 0) != valid:
            raise ArithmeticError("Incorrect classification of contact compliance")
    for rate in (240, 480, 960):
        run(args.executable, rate)
