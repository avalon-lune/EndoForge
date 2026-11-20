# EndoForge Phase 11 — Measurements

The native comparisons and the two short real-window exercises use the existing gallbladder. Use the CSV tables for unrounded values and the technical guide for the step-by-step interpretation. [Technical guide](../../PHASE11.md) · [Build and mesh identities](identity.json) · [Measurement provenance and SHA-256](measurement-provenance.json)

## Native comparisons

| File | Contents |
|---|---|
| [Native comparison](native-comparison.csv) | FEM, XPBD and Phase 11 HYBRID on the same prescribed single-tool and two-tool trajectories. Loaded-step native computation time, primary-reference shape error across all 724 nodes, and signed-vector force RMS for each active tool. |
| [Regional comparison](regional-comparison.csv) | Grasp region, free surface and liver-bed shape errors, equal-region aggregate and individual tool force RMS for closing, loading, release and the entire trace. Includes both numerical reference resolutions. |
| [Force, contact and timing](contact-and-timing.json) | Three current loaded timing repeats per recorded case, loading peak and frame of peak, time to permanent detachment, final force residual, public L3/R1 challenge cases and a worked first-closure interval. |

All three methods see the same prescribed actual tool poses on the teacher-project comparison. These paths were known during development. In the additional development trajectories, only XPBD and HYBRID have current tabulated regional comparisons. An empty right-tool field indicates a single-tool exercise.

**Units and definitions.** Native timing is measured in milliseconds. CSV shape errors are in micrometres, force errors in millinewtons. Each force RMS uses the difference between signed 3D world-coordinate resultants for that tool. Whole-wall RMS weights all 724 nodes equally. Regional RMS gives each of three zones one third of the squared score. h1 and h4 refer to minimum reference substeps per outer frame. The reference is an independent numerical model of the same organ geometry. It supplies no physical organ or handle-force measurements.

**Timing conditions.** The native comparison reports the median of three loaded per-run P95s. FEM and XPBD use their recorded control timing batch. The current hybrid had signed per-jaw auditing on and the original trainer open in its timing batch. Solver time, displayed frame intervals and input-to-visible-motion times measure different events. [Original batch receipts](measurement-provenance.json)

## Real-window measurements

The short demonstration used normal keyboard commands in two separate UE windows. Active operation lasted 9.36 s for the single-tool exercise and 16.69 s for the two-tool exercise. Recorded outputs include jaw contact, tool travel, free recoil, withdrawal, GPU-confirmed movement and display intervals. Software input-to-motion was sampled at three individual onsets. Frame P95 uses the much larger set of consecutive display intervals inside each active exercise. [Window data and individual input bounds](window-observations.json) · [Original viewport images](../../images/phase11/README.md)

**Acceptance scope.** On the more difficult L3 single-tool case, whole-wall h1 loading error was 13.98 µm with HYBRID and 12.34 µm with XPBD. On the known two-tool teacher path the hybrid's loaded native P95 was 10.15 ms against a 10 ms budget. The original 20% target, independent coverage, microslip onset and three final UE runs each for single- and two-tool operation remain outstanding for this build. The real-window tests demonstrate short operation on the existing anatomy. [Engineering status](../../STATUS.md)
