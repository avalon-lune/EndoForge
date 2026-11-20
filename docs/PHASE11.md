# EndoForge Phase 11 — Technical Guide

**A laparoscopic gallbladder trainer with an XPBD predictor, a corotated FEM corrector and a measured reaction at each grasper.** This guide follows one user action from the keyboard to the simulated contact, the accepted tissue shape and the pixels in the Unreal window. It describes the Win64 version exercised on 19 November 2026. The model, solver and UE front end are identified by SHA-256 in the [build record](verification/phase11/identity.json).

[Scene and mesh](#building-the-scene) · [Hybrid algorithm](#one-hybrid-substep) · [Weights](#how-weights-enter-the-step) · [Numerical comparison](#what-the-comparison-shows) · [Real window](#what-happened-in-the-unreal-window) · [Source and build](../Phase11/README.md)

[![Two loaded graspers acting on opposite ends of the gallbladder](images/phase11/dual-pull.png)](images/phase11/dual-pull.png)

*Unreal F7 capture, native state 570 in the two-tool visual take. Both instruments had positive contact on both inner jaws. Each full-window capture is paired with its own native state. The timed exercises ran separately.* [Capture provenance](images/phase11/provenance.json)

## Building the scene

**Authoring.** The editable Blender scene contains an original gallbladder, a liver, a local abdominal environment and landmarks. The authoring pipeline exports separate meshes, textures, the scene description and a mechanical surface with stable material vertex indices. The tool pivots, initial poses, grasp targets and liver-bed site bindings live in this asset set. A material vertex can therefore be followed through grasp, pull and release even when a different part of a jaw touches it. [Editable assets](../Assets/Phase9) · [Blender authoring scripts](../Scripts/BlenderPhase9) · [Asset provenance](../Assets/Phase9/provenance.json)

**Mechanical wall.** The source surface has 362 vertices and 720 triangles. The native program constructs two layers separated by the specified 1.1 mm wall thickness and fills the space between them with 2,160 tetrahedra. Its accepted state contains 724 nodal positions and velocities. A fixed neck seed constrains the wall at one end. At 38 additional sites, weighted compliant attachments connect material nodes to anchors on the static liver. Their current lengths and directions enter the restoring force. The rest lengths allow a site to be loaded and then relax as the tool withdraws. The liver's 14,860-triangle collision surface supplies a separate rigid boundary. [Mesh and attachment definitions](../Assets/Phase9/physics-mesh.json) · [Native anatomy loader](../Phase11/Solver/Physics/AnatomyAsset.h) · [Model construction](../Phase11/Solver/Physics/Phase3Model.h)

![Two projections of the original wall mesh showing its fixed neck and 38 liver-bed attachments](images/phase11/wall-mesh.png)

**Display surface.** UE renders the wall at 92,160 triangles. The finer surface follows the accepted mechanical boundary, with a 0.12 mm bound on the smoothing displacement from its native piecewise-linear surface. Materials, normal maps and lighting are applied to that surface. Thus finely resolved shading and a force at a physical node have different spatial resolutions. The diagram above plots the actual authoring mesh; the first figure shows the final renderer. [Phase 9 rendering code](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer/Phase9Rendering.cpp) · [Display and collision geometry](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer)

**Material inputs.** The measured configuration uses Young's modulus 25,000 Pa, Poisson ratio 0.35, density 1,000 kg/m³ and jaw friction coefficient 0.8. The native physics code uses metres, seconds and newtons. UE scene coordinates use centimetres. Position errors below are converted to micrometres and force errors to millinewtons. These are engineering model inputs; external measurements of organ material and tool loads would be needed for biological calibration. [Model configuration](../Phase11/Solver/Physics/Phase3Model.h) · [Coordinate and state bridge](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer/SimulationBridge.cpp)

## From keyboard to pixels

```mermaid
flowchart TD
    A["UE · selected tool, tip target, roll and jaw command"] -->|"loopback TCP · protocol 5"| B["Native · admit the actual tool motion"]
    B --> C["Choose substep durations from the accepted contact state"]
    C --> D["XPBD · predict the coupled tissue and contact state"]
    D --> E["FEM · evaluate force balance and test a correction"]
    E --> F["Recheck contact, friction and geometric limits"]
    F -->|"retry from saved state"| C
    F -->|"accept"| G["Commit nodes, velocities and signed reactions for each jaw"]
    G --> H["UE · update bound geometry, draw the frame and record its state ID"]
```

1. **Input.** The Unreal PlayerController selects one grasper and requests a movement, roll or change in opening. The other can remain loaded. Each shaft moves about a remote centre. A motion guard uses the actual shaft/jaw geometry and the liver to determine the admissible pose. A requested tip position, a physically accepted tip position and a successful grasp are three distinct observations. [Input handling](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer/TrainingScene.cpp) · [Tool admission](../Phase11/Solver/Physics/Phase6ToolCollision.h)
2. **Transport.** A separate Win64 process advances the mechanical state on a nominal 1/30 s clock. Commands and state arrive over a loopback TCP connection as newline-delimited JSON. The game checks the selected solver, protocol and accepted model/source identity. State IDs, simulation time and applied command sequence numbers let a measurement pair a specific input with its resulting geometry. The bridge gates interaction when feedback goes stale and waits for an acknowledged recovery before admitting normal movement again. [Native loop](../Phase11/Solver/Physics/main.cpp) · [UE bridge](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer/SimulationBridge.cpp)
3. **Presentation.** The game updates the jaw geometry and bound display vertices from accepted states. A scene submission, a ready-to-present callback and a GPU-confirmed pixel readback are successive measurable endpoints. A visible screenshot taken later can prove a pose; timing an input requires the matching command, motion direction and pixel change on the main backbuffer. [Latency instrumentation](../Phase11/UE/Prototype/LapTrainer/Source/LapTrainer/Phase10Latency.cpp)

The implementation uses UE 5.7.4 and D3D12 for interaction and rendering, C++20, SOFA 26.06 and Eigen for native mechanics, CMake and Visual Studio 2022 for native builds, and PowerShell and Python for launch, recording and verification. The command-line controls and the HYBRID executable share the same anatomy; the launcher chooses the appropriate binary and mode. [Build and operation guide](../Phase11/README.md)

## One hybrid substep

**FEM** stands for finite element method. A tetrahedron maps its undeformed shape into the current configuration. In a corotated material model the solver extracts the element rotation and evaluates strain in its local frame. This allows a nearly rigid rotation with little strain, while a stretch or shear produces an elastic response. The model also includes strain-rate damping, inertia and liver-bed attachments. The real-time FEM control uses the SOFA corotational path. The offline numerical reference has its own polar/SVD material evaluation, damping discretisation and sparse Newton implementation. Their differences affect comparisons with the reference. [Production FEM](../Phase11/Controls/Physics/Phase9FEM.h) · [Independent reference](../Phase11/Solver/Reference/CorotatedReference.h)

**XPBD** stands for extended position-based dynamics. In this project it is a compliant, block-based position solver. Starting with the last accepted positions and velocities, it predicts where the nodes would move over the substep. It alternates deformable-material updates with unilateral contact and Coulomb friction constraints. Normal contact can compress a surface. Tangential impulses oppose sliding up to a limit proportional to the compressive load. The two jaw faces and the static liver can all constrain the same wall. [Elastic block](../Phase11/Solver/Physics/XPBDElastic.cpp) · [Contact equations](../Phase11/Solver/Physics/XPBDContact.h)

**HYBRID** uses one wall and one state vector. For a substep of length $h$, it proceeds as follows.

1. **Predict.** Form an inertial target from the accepted nodal velocities, including mass damping. Project the material and contact constraints and obtain a provisional configuration $x_p$ and contact multipliers. The material block already uses corotated tissue mechanics during prediction. At sustained two-tool load, previously accepted contact reactions can seed the next solve.
2. **Measure imbalance.** Evaluate the discrete material, damping, attachment and inertia terms at $x_p$, including the nodal load assembled from the current contact multipliers. In free rows this position-form residual $r$ has units kg·m. Dividing its norm by $h^2$ gives a force scale. Applying the cached rest-configuration metric gives a candidate displacement $d=H_{\mathrm{rest}}(h)^{-1}r$ in metres.
3. **Test a coupled change.** Try $x_p+\alpha d$ and resolve contact on the candidate geometry. In closing, gently approaching or releasing contact, the implementation can first propose nodal displacements and contact-impulse increments together using a condensed contact system. It measures the new bulk and contact residuals. The merit score takes the larger of the two normalised errors. The solver accepts a trial that meets the targets or sufficiently improves that score. An unsuccessful trial restores the prior positions and contact iteration state.
4. **Finish and commit.** A strict contact pass and a final material balance evaluation follow provisional trials as needed. Frame-level checks cover finite states, element volume, surface area, nodal motion and physical bounds. A failed mechanical attempt can retry from the last accepted state with smaller substeps or limited tool movement. Only accepted substeps contribute to contact history and the published force integral. Accepted positions determine the new velocities through $(x_{\mathrm{new}}-x_{\mathrm{old}})/h$. [Predictor and corrector](../Phase11/Solver/Physics/XPBDTissue.h) · [Rest metric and residual](../Phase11/Solver/Physics/XPBDElastic.cpp) · [Frame retries and commit](../Phase11/Solver/Physics/Phase3Model.h)

Under steady two-tool loading the solver reuses contact information to avoid repeating unnecessary work. Its rest metric is cached by substep size, selected mobility columns transfer jaw loads into the wall, and an AVX kernel can evaluate four tetrahedra at a time with scalar fallback. Each optimisation has a limited purpose: a cheaper trial still faces the final contact check. The published hybrid runs with an outer correction budget of three and zero additional linear refinement iterations. [Packed material kernel](../Phase11/Solver/Physics/PackedMaterial.cpp) · [Solver settings](../Phase11/Solver/Physics/HybridSettings.h) · [Launch arguments](../Phase11/Runtime/StartTrainer.ps1)

## How weights enter the step

There is **no constant FEM percentage or XPBD percentage**. XPBD supplies the starting configuration for a residual correction on that same configuration. The following quantities have numerical meanings that can be inspected or reproduced.

| Quantity | How it enters the calculation |
|---|---|
| Contact interpolation | Barycentric coordinates on a triangle identify the material point, interpolate its velocity and distribute contact load to its supporting nodes. |
| Liver-bed weights | Each authored site's weight scales its attachment response. This controls how strongly that part of the wall couples to the fixed organ bed. |
| First-close time fractions | On an eligible first closing frame, a force-weighted estimate of tangential travel sets the duration of each of two real integration intervals. |
| Prior-traction fractions | When all four inner leaflets carried positive normal load on the preceding accepted frame, the solver can transport previous reactions and fit bounded fractions for left tool, right tool and liver. These fractions initialise the contact predictor. |
| FEM line-search factor $\alpha$ | Scales a trial displacement. The ordinary trial starts at one and can halve. A large proposed displacement during steady bilateral loading can request a half-step trial first. Each trial must satisfy the coupled merit test. |
| Iteration budget | The baseline predictor uses three material passes. Previously established bilateral loading uses two. At steady bilateral load the outer corrector allows at most one accepted pass. On the ordinary single-tool path the upper bound is three. Release and changing-gap branches have their own limits. |
| Force averaging | Each accepted substep force contributes in proportion to its actual duration. This matters especially when the two substeps have different lengths. |

[Attachment weights](../Phase11/Solver/Physics/AnatomyAsset.h) · [Traction prediction](../Phase11/Solver/Physics/XPBDContact.h) · [Iteration budgets and trial acceptance](../Phase11/Solver/Physics/XPBDTissue.h) · [Force integration](../Phase11/Solver/Physics/FrameForceAudit.h)

### A worked first-close example

The difficult transition occurs when a jaw that already supports the wall starts closing. A small tangential displacement can change which patch of tissue the grasper carries for the remainder of the pull. Phase 11 handles a specific state: ordinary two-interval single-hand closing, a newly committed open-to-close transition, the active jaw actually moving closed, and exactly one previously loaded inner leaflet. The other hand, release handling and retry paths have distinct rules.

For contact row $i$, use the previously accepted normal impulse and duration to obtain its load $w_i$. Let $n_i$ be its unit normal and $P_i=I-n_i n_i^\mathsf{T}$ the tangential projector. Interpolate the tissue velocity $v_i$ at its barycentric material point. Follow the **same point on the rigid jaw** through its old and proposed poses to obtain its travel $\Delta q_i$. With outer step $H$ the code measures

$$
a_i=\|P_i H v_i\|,\qquad b_i=\|P_i(\Delta q_i-Hv_i)\|,\qquad
\rho=\frac{\sum_i w_i a_i}{\sum_i w_i b_i}.
$$

For a sufficiently resolved relative sweep, the implementation bounds $\rho$ to $[1/32,1/2]$ and rounds it to the nearest permitted short interval: 1, 2, 3, 4, 5, 6, 7, 8, 10, 12 or 16 ticks out of 32. It integrates the **long interval first**, then the short interval. Both advance tissue, tool pose and contact. Unloaded, invalid or unresolved measurements fall back to the parent timing rule.

On step 160 of the public L3 case, the wall travelled **27.92 µm** tangentially and the relative sweep was **120.02 µm**. Their ratio was **0.2326**. The solver actually took **25/32** and **7/32** of the frame, equivalent to **26.04 ms and 7.29 ms of simulated time** at 30 Hz. The contact-derived split affected this first closure only. The committed continuation fraction in this trace was **27/32**, calculated by the existing closing rule. A first-frame improvement can therefore coexist with larger errors later in the pull. [Time estimator](../Phase11/Solver/Physics/TravelClock.h) · [Integration branch](../Phase11/Solver/Physics/Phase3Model.h) · [Analytic component checks](../Phase11/Solver/Tests/TravelClockChecks.cpp) · [Measured interval and impulse](verification/phase11/contact-and-timing.json)

## What a tool-force measurement means

The solver reports the signed three-dimensional contact reaction **on the instrument**, in world coordinates. For tool $k$ with two jaw faces, its accepted frame mean is

$$
\bar{\mathbf F}_k=\frac{\sum_s h_s(\mathbf F_{k,0,s}+\mathbf F_{k,1,s})}{\sum_s h_s}.
$$

Here $s$ ranges over accepted substeps and $h_s$ is each substep's actual duration. In the positional solver the force scale is the position multiplier divided by $h_s^2$. The audit checks the jaw-to-tool sum, sample validity and the sum of accepted durations. A reported force curve is a time series of these signed vectors. A peak is the maximum norm of the frame mean over a specified interval. Large opposing forces on the two jaw faces can partly cancel in this resultant. [Per-jaw accounting](../Phase11/Solver/Physics/TeacherFrameForceAudit.h) · [Frame integration](../Phase11/Solver/Physics/FrameForceAudit.h)

The opening command, the first time the jaws are visibly open, permanent loss of tissue contact and the end of recoil can occur at different times. On the historical teacher two-tool replay, peak reactions were **21.94 / 43.68 mN** for the left/right instruments. The h4 reference had **21.81 / 42.74 mN**. Peaks occurred at the same steps, **495 / 567**. Permanent detachment took **86 / 2** steps from the opening command; the final 90 steps had zero residual force for both hands. The local onset of microslip requires a separate contact-row observation. Independent microslip confirmation for this revision is still open. There is no calibrated haptic device in these measurements. [Force and contact events](verification/phase11/contact-and-timing.json)

## What the comparison shows

The original teacher-project trajectories use prescribed **actual** jaw poses: 601 native frames for single-tool and 959 for two-tool motion. The registered loading windows span steps 158–289 and 406–625 respectively. They were already public when the current revision was developed. Here they serve as regression cases. The replay verification compared physical positions, velocities, jaw state and force records across the three current timing repeats.

**Three operating modes.** The shape column below is positional RMS over all 724 nodes during loading against the primary h1 numerical reference. The force columns are RMS of the 3D vector difference. The native timing statistic is the median of three per-run loaded-step P95s. The FEM and XPBD control timings come from the earlier batch. The hybrid used its current binary with per-jaw auditing enabled and the existing trainer open. These measurements describe the observed system costs; an isolated estimate of algorithm-only speedup would require a matched measurement configuration.

| Tools | Mode | Native P95 (ms) | Whole-wall h1 RMS (µm) | Left force RMS (mN) | Right force RMS (mN) |
|---|---|---:|---:|---:|---:|
| Single | FEM | 20.39 | 143.61 | 0.833 | — |
| Single | XPBD | **4.12** | 12.29 | 0.448 | — |
| Single | Phase 11 HYBRID | 8.80 | **9.44** | **0.115** | — |
| Two | FEM | 22.71 | 192.92 | 1.888 | 7.079 |
| Two | XPBD | 14.33 | 85.81 | 0.837 | 1.567 |
| Two | Phase 11 HYBRID | **10.15** | **14.74** | **0.278** | **0.471** |

**Reference refinement.** h1 and h4 refer to minimum reference substeps per outer frame. The h4 analysis computes an RMS in each of three regions (grasp neighbourhood, free surface and liver bed), then the root mean square of the three region scores. Each region receives one third of the *squared* score. This weighting is for evaluation only. Reusing the recorded trajectory with a finer reference can change the ranking. The real-time FEM control and the offline reference also have different material and damping discretisations. [Native table](verification/phase11/native-comparison.csv) · [Regional scores and force RMS](verification/phase11/regional-comparison.csv) · [Method and source receipts](verification/phase11/measurement-provenance.json)

![Three-mode comparison of equal-region shape error during traction and after opening](images/phase11/shape-comparison.png)

| Teacher trajectory · h4 equal-region shape RMS (µm) | FEM | XPBD | Phase 11 HYBRID |
|---|---:|---:|---:|
| Single · sustained traction | 134.52 | 23.37 | **15.97** |
| Single · after opening | 35.71 | 12.37 | **4.52** |
| Two · sustained traction | 193.92 | 84.39 | **21.04** |
| Two · after opening | 25.37 | 18.72 | **5.92** |

On the teacher path, single-tool release error was 63.5% lower than XPBD, and two-tool sustained traction error was 75.1% lower. During two-tool loading, h4 left/right force RMS was **0.298 / 0.898 mN** for HYBRID, **0.946 / 2.114 mN** for XPBD and **1.797 / 7.136 mN** for FEM. A lower error means closer agreement with this numerical reference. The separate development paths, both reference resolutions, all three individual regions and per-tool values are available for inspection. [Per-region and per-tool data](verification/phase11/regional-comparison.csv)

**Why acceptance remains open.** The numerical target calls for at least 20% lower h1 whole-wall loaded shape error and active-tool force error relative to pure XPBD, together with a native loaded P95 of at most 10 ms. On the challenging public L3 single-tool path, h1 whole-wall error increased from **12.34 to 13.98 µm**. Against h4, three-region traction error fell from **59.92 to 48.04 µm** (19.83%) and release error fell from **8.12 to 6.80 µm** (16.20%). The R1 single-tool case did better on h4 shape: **20.88 to 14.15 µm** during traction and **15.78 to 1.78 µm** after opening. The current two-tool teacher timing also exceeds the budget by **0.15 ms**. These are results on known gallbladder paths. Transfer to a different tissue model and new independent acceptance remain unverified. [Challenge and timing records](verification/phase11/contact-and-timing.json)

## What happened in the Unreal window

The short check drove the ordinary training controls in two fresh windows, one single-tool and one two-tool. A separate visual pass took F7 state-and-image snapshots at traction, opening and withdrawal. That separation keeps the time spent freezing a frame and encoding its image out of the latency measurements. [Single-tool images](images/phase11/README.md#single-instrument) · [Two-tool images](images/phase11/README.md#two-instruments)

| Observed in the timed exercise | Single tool | Two tools |
|---|---:|---:|
| Active operation | 9.36 s | 16.69 s |
| Loaded movement | 2.09 mm | Left 1.64 mm, right 1.69 mm |
| Withdrawal before the end of the take | 25.43 mm | Left 25.31 mm, right 25.42 mm |
| Active display interval P95 / maximum | 33.94 / 36.59 ms | 34.55 / 49.93 ms |
| GPU-confirmed motion after individual traction-key events | About 94 ms | Right 100 ms, left 107 ms |
| Time to input-ready at startup in this run | 67.4 s | 2.8 s |

Both tools remained loaded through all 84 two-tool traction samples. In the 289 single-tool and 508 two-tool recorded states, the jaw–gallbladder penetration measure was zero; the geometry check found no jaw intersections with the static liver surface or between opposing instruments. All three withdrawals ended with zero contact rows and force. The wall showed damped recoil, including a small rebound on the single-tool path. At one simulated second after all tools cleared, whole-wall RMS displacement from that take's **starting shape** was **0.167 / 0.058 mm**. At three seconds it was **0.0075 / 0.0029 mm**. These are motion amplitudes in the live model; reference-solver errors are reported separately above.

The three input samples pair the direction key with a change in the appropriate instrument's main-window pixels, confirmed by GPU readback. They do not supply a statistically meaningful input-latency P95. The display-interval P95s use 457 and 805 consecutive intervals wholly inside the active windows. Including capture boundaries, the full-capture maxima were 84.73 and 81.31 ms. The demonstration did not reproduce a 400 ms stall. The short observation cannot establish worst-case latency, long-duration throughput or a sensor-to-photon measurement. [Window observations and individual sample bounds](verification/phase11/window-observations.json)

## Presenting this version

Use **H** in the matching launcher. Allow the opening view to finish preparing before the demonstration. Start with one grasper, hold traction long enough to see the fundus follow, then open and withdraw. With both graspers loaded, move them apart and open one first: the remaining tool can still carry the tissue. The open/withdrawn images make this distinction visible even from a fixed camera. [Controls and build](../Phase11/README.md) · [Original screenshots](images/phase11/README.md)

The demonstration supports an engineering claim about this anatomy and these motions: one stateful hybrid can support grasp, traction, release and retreat, with independently measured tool reactions. The published evidence also identifies where pure XPBD is cheaper, how the result changes with reference resolution, and where the original 20% criterion is missed. A broader performance or biological claim would require additional independent trajectories, material experiments and force measurements. [Project status](STATUS.md) · [Public measurement index](verification/phase11/README.md)
