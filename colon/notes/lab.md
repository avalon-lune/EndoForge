[EndoForge](../../README.md) / [Numerical studies](../README.md) / Worked results

# A probe and a fold

These experiments use generated geometry. Both can be run from the repository root in the [NumPy environment](../README.md).

## Vary thickness while keeping the probe motion fixed

![Three force traces under the same prescribed motion.](../figures/probe.jpg)

The probe advances 1 mm over 0.25 seconds, holds for 0.25 seconds and withdraws. Each trace contains 961 samples over two seconds. The figure shows the first second. The three thickness values are **ratios** to the reference thickness.

```python
from colon.examples.indentation import simulate

for ratio in (0.8, 1.0, 1.2):
    trace = simulate(thickness=ratio, hz=480)
    start, end, free = (trace[i] for i in (120, 240, 360))
    print(ratio, round(1000 * start.force_n, 3),
          round(1000 * end.force_n, 3), round(free.displacement_mm, 6))
```

| Thickness ratio | Force at 0.25 s (mN) | Force at 0.50 s (mN) |
|---:|---:|---:|
| 0.8 | 75.108 | 59.650 |
| 1.0 | 81.228 | 64.514 |
| 1.2 | 85.463 | 67.880 |

At reference thickness the reaction drops by **20.58%** between the two samples. This includes the change in probe velocity at the start of the hold. The model's rate-dependent term responds quickly to that change. The two endpoints alone cannot establish a material relaxation time.

The probe has zero normal force by 0.75 s. The simulated depression at that time is **0.085192 mm**. Read `displacement_mm` for this quantity. The `recovery` field records a dimensionless history variable downstream of the contact solve.

[Probe implementation](../examples/indentation.py) · [Contact update](../mechanics/contact.py) · [Reference samples](../examples/indentation_reference.csv)

## Lift a tapered sheet

![The projected rest and equilibrium meshes of the same generated sheet.](../figures/specimen.jpg)

```sh
python -m colon.examples.fold --output fold.gltf
```

The example fixes 25 root nodes, prescribes three grip nodes and solves for the remaining 372 nodes. The central grip node moves by **(1.6, −0.7, 2.9) mm**. In a reference run the largest unbalanced force at a free node was **9.72 × 10⁻⁷ N**. That value checks numerical convergence on this specimen.

The exported glTF contains both faces at the final pose. The wet-film update interpolates toward that pose to exercise the optical calculation. The intermediate states are not a time-resolved mechanical trajectory.

[Change the mesh](../model/README.md) · [Read the fold driver](../examples/fold.py) · [Inspect the export interface](../unreal/README.md)
