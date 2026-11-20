# EndoForge Phase 11

A two-instrument laparoscopic trainer built around an original gallbladder model. Move a grasper in Unreal Engine and a native C++ solver computes how the wall stretches against the liver bed, how it recoils on release, and how much force each jaw transmits.

[**Technical guide**](docs/PHASE11.md) · [Run and build](Phase11/README.md) · [UE capture gallery](docs/images/phase11/README.md) · [Measurement data](docs/verification/phase11/README.md)

[![Two instruments grasp opposite ends of the gallbladder in the Phase 11 Unreal viewport](docs/images/phase11/dual-pull.png)](docs/images/phase11/dual-pull.png)

*Opposed traction in the actual Unreal viewport. At this captured state both graspers are carrying the wall. In the separately timed exercise, their tips moved 3.19 mm farther apart. Maintained by [Avalon](https://github.com/avalon-lune).*

## From a contact test to two-handed traction

![Technical roadmap from specimen contact and replay to the gallbladder and hybrid solver](docs/images/phase11/roadmap.svg)

Phase 10 supplied the FEM and XPBD controls. Phase 11 adds a third mode on the same geometry. XPBD predicts a contacting configuration. A corotated FEM calculation measures the remaining material imbalance, proposes a displacement and checks contact again. During the first loaded closing motion, the solver uses the relative travel of tissue and jaw to divide the frame into two physical substeps. [How the hybrid works](docs/PHASE11.md#one-hybrid-substep) · [Phase history](docs/MILESTONES.md)

## Grasp, open, withdraw

| Single-tool traction | Both jaws open | Instruments withdrawn |
|:---:|:---:|:---:|
| [![Left grasper drawing the fundus down](docs/images/phase11/single-pull.png)](docs/images/phase11/single-pull.png) | [![The two instruments opened after opposed traction](docs/images/phase11/dual-open.png)](docs/images/phase11/dual-open.png) | [![The tissue clear of both tools after withdrawal](docs/images/phase11/dual-withdrawn.png)](docs/images/phase11/dual-withdrawn.png) |

Each image has a matching native state. In the two short timed windows, the single tool withdrew **25.43 mm**. The two tools withdrew **25.31 mm** and **25.42 mm**. All three withdrawals ended with zero contact and zero resultant force. The longest display interval during active operation was **36.59 ms** with one tool and **49.93 ms** with two. [Window data and timing definitions](docs/verification/phase11/README.md#real-window-measurements)

## FEM, XPBD and the Phase 11 hybrid

On the same prescribed tool motions, HYBRID had the smallest loaded whole-wall and instrument-force errors of the three operating modes. Single-tool XPBD was the fastest. Under two-tool loading HYBRID had the lowest observed native P95. The control and hybrid timing batches were recorded separately. [Measurement definitions and conditions](docs/verification/phase11/README.md)

| Operating mode | Single-tool time (ms) | Single-tool shape (µm) | Two-tool time (ms) | Two-tool shape (µm) | Two-tool force, left / right (mN) |
|---|---:|---:|---:|---:|---:|
| FEM | 20.39 | 143.61 | 22.71 | 192.92 | 1.888 / 7.079 |
| XPBD | **4.12** | 12.29 | 14.33 | 85.81 | 0.837 / 1.567 |
| **HYBRID** | 8.80 | **9.44** | **10.15** | **14.74** | **0.278 / 0.471** |

Time is the median of three per-run loaded-step P95s. Shape is RMS position error over 724 nodes against the h1 numerical reference. Force is 3D vector RMS against the same reference. The figure below uses a finer reference (h4) and gives equal weight to the grasp region, free surface and liver bed.

![FEM, XPBD and HYBRID regional shape errors during traction and after opening on the same gallbladder](docs/images/phase11/shape-comparison.png)

**Engineering status.** The demonstration exercised grasp, traction, opening and retreat. On a more difficult single-tool trajectory, h1 whole-wall error was **13.98 µm** for HYBRID and **12.34 µm** for XPBD. The two-tool teacher-path timing was **10.15 ms** against a 10 ms budget. The original numerical targets and three final UE runs each for single- and two-tool operation remain outstanding. [Technical comparison](docs/PHASE11.md#what-the-comparison-shows) · [Engineering status](docs/STATUS.md)

## Run or inspect the project

With the matching Win64 demonstration package, open `StartTrainer.cmd` and choose **H** for the hybrid, **F** for FEM or **X** for XPBD. **F10** returns to the launcher. This repository distributes the source, editable anatomy, measurements and images. The compiled Win64 package is distributed separately.

| Area | Entry point |
|---|---|
| Original anatomy | [Blender model, physics mesh and scene assets](Assets/Phase9) |
| Native physics | [Phase 11 hybrid and reference](Phase11/Solver) · [FEM and XPBD controls](Phase11/Controls) |
| Interaction and rendering | [Unreal project](Phase11/UE/Prototype/LapTrainer) · [Launcher](Phase11/Runtime) |
| Reproduction | [Build instructions](Phase11/README.md) · [Build and asset identities](docs/verification/phase11/identity.json) |
| Project history | [Milestones 1–11](docs/MILESTONES.md) · [Development roadmap](docs/ROADMAP.md) |
