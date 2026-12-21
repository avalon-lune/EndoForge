[EndoForge](../../README.md) / Source guide

# From the grasper to the rendered surface

A single lift involves several kinds of motion. The tool advances, a neighboring
loop carries part of the load, and the fold bends near the jaws. Keeping these
motions distinct makes it possible to ask what would change if the same
instrument touched a thicker or less supported region.

[Run the studies](../README.md) · [Read the numerical results](experiments.md) ·
[Inspect the anatomy](mechanics.md)

## 1. Support, local compliance and memory

The middle column identifies the implementation in the research scene.
The links in the last column open independent numerical implementations in
this repository. They isolate the corresponding mechanisms on small specimens.

| Physical question | Research implementation | Public source |
|---|---|---|
| Which motions can the bulk tissue carry? | `v21_material.py`, `basis` | [Ritz fields and derivatives](../mechanics/support.py) |
| How is the loaded reference pose supported? | `Gravity70/model.py` | [Support pressure, prestress and separable bearing forces](../mechanics/support.py) |
| How can a small probe cause local indentation? | `local_v40.py`, `local40.h` | [Tetrahedral Fourier response and spline transfer](../mechanics/contact.py) |
| How does thickness change compliance? | `V60/coupled.py`, `condense` | [Thickness-dependent normal kernel](../mechanics/contact.py) |
| How does the attachment react to a moving seat? | `V51/memory.h`, `attachment::Layer` | [Maxwell attachment and reduced mobility](../mechanics/memory.py) |
| How long does a depression persist? | `V60/layer.py`, `Relax.step` | [Fast and slow Kelvin histories](../mechanics/memory.py) |
| When does the tool separate? | `contact_v40.cpp`, `integrate` | [Python contact update](../mechanics/contact.py) and [C++20 two-site solver](../native/two_site.cpp) |

A spatially constant correction would displace every point equally. The
normal kernel removes the zero-frequency term before transforming back to
material space. Clamping the spectrum retains a positive semidefinite
periodic response. The whole-organ degrees of freedom can still carry
global motion.

To see local recovery, keep probe travel fixed while changing relative
thickness. Both runs use the same sampling rate and observation times.

```python
from colon.examples.indentation import simulate

for ratio in (0.8, 1.0, 1.2):
    history = simulate(thickness=ratio, hz=480)
    print(ratio, history[120].force_n, history[360].displacement_mm)
```

The forces are in newtons and displacement is in millimeters. These are
generated patch experiments. The two fixed-base sites reported in the
[numerical study](experiments.md) used a different loading protocol.

## 2. Fold and wall

| Physical quantity | Research implementation | Public source |
|---|---|---|
| Surface pairing and local mass | `Leaf70/thickness.py` | [Paired sections](../model/section.py) |
| Directional tension | `Leaf70/mechanics.py` | [Fiber energies and nodal forces](../model/fibers.py) |
| Finite strain, thickness and bending | `V50/shell50.cpp` and `Leaf70/mechanics.py` | [Quasistatic shell](../model/shell.py) |
| Differential wall reaction | `Leaf70/attachment.py`, `WallLoad.at` | [Transfer, averaging and rigid projection](../model/reactions.py) |

When load returns to the host, the carrier already represents some force
and torque. The local correction removes that resultant and moment before
applying the remaining differential traction. A small residual verifies the
projection itself. It cannot establish convergence of the full coupled model.

The [fold example](../examples/fold.py) prescribes a small grip region and
a fixed root. It minimizes elastic energy to obtain one equilibrium.
The optical calculation then uses a smooth path to that pose. The full
scene uses time-dependent contact and a partitioned local update.

## 3. Jaw motion and contact history

A contact can break on one jaw while it persists on the other. The
[friction model](../interactions/friction.py) stores tangential displacement
by jaw and material point, then discards that state at separation. The
[replay guard](../interactions/guard.py) uses the previous observation to
accept or reject a proposed step. These tests are for offline simulation.

In the source scene `guard72/guard72.cpp` and `guard_policy72/policy72.py`
implement guarded replay. In V7.2.1, `exposure721.py` changes tool travel and
orientation, `witness721.py` tests interrupted contact, and `measure721.py`
quantifies the wall response. The
[public measurement code](../validation/motion.py) computes a proper rigid
fit on the target surface, an area-weighted displacement percentile and
the connected deformation area. The [tests](../tests/test_motion.py) include
a detached neighbor that slides by 10 mm while the target stays still.

## 4. Surface state and rendering

| Stage | Full-scene tools | Implemented here |
|---|---|---|
| Surface design | Blender, procedural geometry and anatomy maps | [Generated tapered specimen](../examples/fold.py) |
| Wet-film transport | `WetV30/wet_v30.cpp` and `Optics70` | [Conservative surface flux](../optics/film.py) |
| Renderer interface | `WholeColonScene.cpp`, Unreal Engine 5.7.4, DirectX 12 and DXR | [Vertex streams](../unreal/streams.py) and [glTF export](../unreal/gltf.py) |
| Geometry checks | Embree and oneTBB, Warp and CUDA for selected multi-view checks | [Section contours](jaw-sections.json) and [measurement tests](../validation/README.md) |
| Numerical sensitivity | `Reference70/mixed70.h`, `benchmark.py` and native time-step runs | [Recorded measurements](time-step.csv) and [independent contact check](../native/README.md) |

The numerical studies run on the CPU. The frequencies of the original
time integration are in simulation time. They do not indicate rendering
speed. The public interface exports mesh attributes for inspection. A full
Unreal renderer, original scene assets and runtime binaries are outside the
scope of this module.

[Development history](history.md) · [Provenance and license scope](../THIRD_PARTY.md)
