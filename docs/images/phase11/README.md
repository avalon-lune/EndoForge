# EndoForge Phase 11 — Unreal capture gallery

Six original 1920 × 1080 images show the existing gallbladder under one or two graspers. Each F7 main-viewport capture froze the scene and saved the accepted native state. Select an image for the original resolution. The contact flags below come from those same states. [Image and state digests](provenance.json) · [Build identity](../../verification/phase11/identity.json)

## Single instrument

| Traction · state 465 | Open · state 708 | Withdrawn · state 1022 |
|:---:|:---:|:---:|
| [![Left grasper under load](single-pull.png)](single-pull.png) | [![Left jaw opened after pulling the wall](single-open.png)](single-open.png) | [![The tool withdrawn from the relaxed wall](single-withdrawn.png)](single-withdrawn.png) |

During traction the left tool held the wall and the right tool was clear. Both grasp flags were false in the two later snapshots.

## Two instruments

| Opposed traction · state 570 | Open · state 904 | Withdrawn · state 1215 |
|:---:|:---:|:---:|
| [![Two tools loading opposite regions of the wall](dual-pull.png)](dual-pull.png) | [![The two graspers open](dual-open.png)](dual-open.png) | [![Both instruments withdrawn](dual-withdrawn.png)](dual-withdrawn.png) |

At state 570 both graspers held the tissue. Both grasp flags were false in the two later snapshots. In a separately timed run the distance between the tool tips increased by 3.19 mm during traction. That run used asynchronous GPU readback and ordinary control inputs. Its step IDs and durations belong to that run alone. [Timed window records](../../verification/phase11/window-observations.json)

## Figures and source data

The [wall mesh figure](wall-mesh.png) projects the [original mechanical surface](../../../Assets/Phase9/physics-mesh.json) and marks the fixed neck and authored liver-bed attachments. The [shape comparison](shape-comparison.png) plots the measured h4 three-region error for all three methods from the [regional table](../../verification/phase11/regional-comparison.csv). The [development roadmap](roadmap.svg) follows the [phase history](../../MILESTONES.md).
