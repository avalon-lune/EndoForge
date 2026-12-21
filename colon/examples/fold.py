# SPDX-License-Identifier: Apache-2.0
"""Lift a synthetic paired sheet and inspect its mechanical and optical state.

Run from the repository root with `python -m colon.examples.fold`. Add
`--output fold.gltf` to save a standalone mesh of the final pose.
"""

import argparse
import json
from pathlib import Path

import numpy as np

from ..model.reactions import return_loads
from ..model.section import dot, paired_section, surface_metrics
from ..model.shell import Shell
from ..optics.film import SurfaceFilm
from ..unreal.gltf import write_gltf
from ..unreal.streams import encode_frame, mesh_channels


def specimen(rows=25, columns=16):
    """An analytic, tapered patch with no dependency on an anatomy asset."""
    v, u = np.meshgrid(np.linspace(-1, 1, rows), np.linspace(0, 1, columns), indexing="ij")
    x = 8 * u * (1 + 0.04 * np.cos(4 * v))
    y = 7 * v * (1 + 0.12 * u)
    z = (0.42 * np.sin(6 * v + 0.8 * u) * u + 0.15 * np.sin(2.8 * u)
         + 0.17 * np.cos(2.3 * v))
    mid = np.column_stack([a.ravel() for a in (x, y, z)])
    grid = np.arange(rows * columns).reshape(rows, columns)
    corner = grid[:-1, :-1].ravel()
    faces = np.concatenate([corner[:, None] + [0, 1, columns + 1],
                            corner[:, None] + [0, columns + 1, columns]])
    _, _, normal = surface_metrics(mid, faces)
    thickness = 0.6 - 0.2 * u + 0.07 * np.cos(4 * v + 3 * u)
    offset = 0.5 * thickness.reshape(-1, 1) * normal
    section = paired_section(mid + offset, mid - offset, faces)
    return section, grid, u, v


def _angle(a, b):
    sine = np.linalg.norm(np.cross(a, b), axis=1)
    return float(np.degrees(np.arctan2(sine, dot(a, b))).max())


def run(output=None):
    section, grid, u, v = specimen()
    mid = section.mid_mm
    axial = np.gradient(mid[grid], axis=1).reshape(-1, 3)
    shell = Shell(section, axial, modulus_kPa=18)
    root = (u == 0).ravel()
    grasp = ((u == 1) & (np.abs(v) < 0.16)).ravel()

    # Only the marked positions are prescribed. Interior offsets initialize
    # the equilibrium iteration and are then free to change.
    pull = np.array([1.6, -0.7, 2.9])
    guess = mid + (u**2 * np.exp(-2 * v**2)).reshape(-1, 1) * pull
    result = shell.solve(guess, root | grasp, tolerance_N=1e-6, max_iterations=1200)
    upper, lower = shell.skins(result.xyz_mm, result.response.thickness_ratio)

    # Use a two-column strip as an illustrative host mesh. Each attachment is
    # directly over the first vertex of its row in this strip.
    strip = grid[:, :2].ravel()
    wall = mid[strip]
    ids = np.arange(0, len(strip), 2)[:, None]
    reactions = return_loads(wall, section.area_mm2[strip], ids,
                             np.ones_like(ids), -result.support_N[root])
    grasp_force = result.support_N[grasp].sum(axis=0)

    # Prescribe a smooth path to the solved pose for the optical calculation.
    # Its scalar footprint is an illustrative proxy for the grasp load.
    rest, _ = shell.skins(mid, np.ones(len(section.faces)))
    film = SurfaceFilm(rest, section.faces, depth_um=39)
    center = grid[len(grid) // 2, -1]
    footprint = film.footprint(center, np.linalg.norm(grasp_force), radius_mm=1.8)
    for k in range(1, 16):
        fraction = 0.5 - 0.5 * np.cos(np.pi * k / 15)
        xyz = (1 - fraction) * rest + fraction * upper
        frame = film.advance(xyz, 1 / 15, fraction * footprint)

    tangent = np.gradient(upper[grid], axis=1).reshape(-1, 3)
    streams = encode_frame(upper, frame, tangent)
    channels = mesh_channels(streams)
    coat, substrate = channels.reconstruct()
    if output is not None:
        write_gltf(output, upper, section.faces, frame, lower_mm=lower)

    return {
        "vertices": len(mid),
        "triangles": len(section.faces),
        "rest_volume_mm3": float(section.volume_mm3.sum()),
        "iterations": result.iterations,
        "max_free_residual_N": result.free_residual_N,
        "grasp_resultant_N": grasp_force.tolist(),
        "energy_mJ": result.response.energy_mJ,
        "fiber_energy_mJ": result.response.fibers_mJ.tolist(),
        "local_wall_resultant_N": float(np.linalg.norm(reactions.local_N.sum(axis=0))),
        "local_wall_moment_N_mm": float(np.linalg.norm(np.cross(wall, reactions.local_N).sum(axis=0))),
        "film_volume_mm3": float(frame.volume_mm3.sum()),
        "film_volume_change_mm3": float(frame.volume_mm3.sum() - film.rest_volume.sum()),
        "max_tilt_deg": _angle(frame.normal, frame.wet_normal),
        "max_coat_error_deg": _angle(frame.wet_normal, coat[:, [1, 0, 2]]),
        "max_substrate_error_deg": _angle(frame.normal, substrate[:, [1, 0, 2]]),
        "motion_film_base_bytes": [len(block) for block in streams.blocks()],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="New .gltf file for the solved pose")
    args = parser.parse_args()
    print(json.dumps(run(args.output), indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
