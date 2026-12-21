# Elastic fold on a paired mesh

A material point on one face has a known partner on the other. This lets us measure thickness even when a fold passes close to another surface. The [example](../examples/fold.py) builds a tapered sheet from analytic curves, holds its root and lifts three vertices along its free edge. The interior nodes relax to a static equilibrium. The calculation needs NumPy and runs independently of any scene assets.

Run these commands from the repository root. The second creates a new file.

```bash
python -m colon.examples.fold
python -m colon.examples.fold --output fold.gltf
python -m unittest discover -s colon/tests -p "test_geometry*.py"
```

The report separates the gripped-edge resultant, stored energy, largest residual on a free vertex, and resultant and moment of the local host load. The film and normal diagnostics describe a separate [optical calculation](../optics/README.md). The [glTF snapshot](../unreal/README.md) shows the final pose.

## Supply a different sheet

Use two `N × 3` arrays of positions in millimeters and one `M × 3` array of zero-based triangle indices. All vertices must participate in consistently wound triangles. The correspondence between faces comes from their material indices. Provide one axial direction at each node, with consistent signs across neighbors. The transverse direction defaults to the cross product of the reference normal and axial direction.

`paired_section` orients each connected sheet toward the first input face using its area-weighted signed separation. It reverses a component's winding if needed and rejects pairs crossing within a component. Where all pair projections vanish, the supplied winding defines the upper side and the numerical thickness floor applies. Use the returned `section.faces` for subsequent surface and optical calculations.

```python
import numpy as np
from colon.model.section import paired_section
from colon.model.shell import Shell

mid = np.array([[0, 0, 0], [2, 0, 0], [0, 1, 0], [2, 1, 0]], float)
faces = [[0, 1, 3], [0, 3, 2]]
section = paired_section(mid + [0, 0, 0.2], mid - [0, 0, 0.2], faces)
shell = Shell(section, np.tile([1, 0, 0], (4, 1)), modulus_kPa=12)
fixed = mid[:, 0] == 0
load = np.zeros_like(mid)
load[~fixed, 0] = 0.0002
state = shell.solve(mid, fixed, external_N=load)
upper, lower = shell.skins(state.xyz_mm, state.response.thickness_ratio)
print(state.free_residual_N, state.response.energy_mJ)
```

For displacement control, put the desired positions into the fixed rows of the first argument. The remaining coordinates serve as an initial guess. `solve` minimizes the elastic potential minus external work with a limited-memory BFGS search and backtracking. It raises an error if the requested force tolerance is still unmet at the iteration limit. Roots and tools must provide enough constraints to balance the applied loads.

## Stored energy and reactions

| Module | Calculation |
|---|---|
| [section.py](section.py) | Project each material pair onto the area-weighted unit normal of its midpoint mesh. Apply a 0.06 mm lower bound to the absolute projection. Integrate linear thickness as triangle area times mean nodal thickness. Lump one third of each integrated volume to each corner. |
| [fibers.py](fibers.py) | Resolve two unit material lines in each reference triangle and transport them using the deformed edges. Return the tensile potential, the negative energy gradient and both stretches. |
| [shell.py](shell.py) | Add finite-strain membrane, through-thickness and interior hinge energies. Evaluate or minimize the combined potential. |
| [reactions.py](reactions.py) | Average loads over new intervals, scatter incremental reactions by the transpose of the attachment interpolation, and separate the force and torque carried by the coarse motion. |

For each triangle, let `F` be the in-plane deformation gradient expressed as a 3 × 2 matrix, `R` its polar factor and `J` the current-to-rest area ratio. The matrix energy density and minimizing transverse stretch are

```text
W = μ ‖F − R‖² + μ (q − 1)² + K (Jq − 1)² / 2
q = (2μ + KJ) / (2μ + KJ²)
```

Here `μ = E / (2(1+ν))` and `K = bulk_scale × 2μν / (1−2ν)`. Both are in N/mm² after conversion from kPa. A dihedral change `Δθ` contributes `k Δθ² / 2`, where the hinge stiffness scales with the cube of the mean thickness and the ratio of edge length to the two opposing altitudes.

A fiber starts carrying tension above its recruitment stretch. For excess stretch `s ≥ 0`, the energy derivative with respect to stretch is `g s² / (s + 0.085)`. The axial and transverse gains are `0.34` and `0.105` times the element's `E × volume × fiber_scale`. Their recruitment stretches are `1.053 + slack` and `1.102 + slack`. Energies in N·mm equal millijoules.

`return_loads` expects forces on the wall. Negate sheet support forces and subtract any seated preload in the same sign convention. The mapped force satisfies discrete virtual work before projection. The area-weighted split leaves the local load with zero resultant and torque up to roundoff. Use the local term only if the coarse model already carries the other term. `interval_means` accepts increasing source and target interval boundaries in seconds over the same span.

## Technical origin and scope

The mathematical references in the EndoForge research tree are `Mechanics/Leaf70/thickness.py`, `Mechanics/Leaf70/attachment.py` and `Mechanics/V50/shell50.cpp`. The Python implementation here is independently written. It combines a static elastic reduction with a new minimizer and synthetic specimen. No native runtime, registered geometry or material chart is required.

The solver has no self-contact, collision detection, friction, time integration or independent director degrees of freedom. `skins` offsets vertices along the current normal using reference-area averages of the solved stretches. Strong curvature can make offset surfaces intersect. Check the resulting geometry before using the output in another calculation. The example cannot reproduce the full [recorded motion studies](../notes/experiments.md).
