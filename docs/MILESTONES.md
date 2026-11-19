# EndoForge milestones 1–11

Phase 10 delivered selectable FEM and XPBD with a shared gallbladder and two instruments. Phase 11 Game04 introduced the load-conditioned hybrid solver with full-frame instrument reactions, registered native comparisons and UE window measurements. [Game04 source and build](../Phase11/README.md) · [Chinese technical report](PHASE11.zh-CN.md)

Author and maintainer: **Avalon**. My development sequence moves from technical manipulation to anatomy and a shared rendering/data foundation. Later features do not retroactively change earlier delivery acceptance.

| Stage | Implemented result | Boundary |
|---|---|---|
| 1 | UE/native bridge and keyboard/mouse grasp–traction–release | Initial technical interaction |
| 2 | Thick tetrahedral pad, opposing-jaw friction, detailed instruments | Engineering materials, not biological calibration |
| 3 | Grasper/scissors coordination, connectivity changes and continued post-cut deformation | Thin membrane, not general organ dissection |
| 4 | Flat/curved specimens, configuration identity, recording/replay, state/image snapshots | Technical specimens, not anatomy |
| 4 correction | Curved straight-retreat contact/mapping repair and expanded angle/speed/path coverage | Finite tested range |
| 5 | Original Blender anatomy, gallbladder wall FEM, liver-bed attachment, two graspers and stereo samples | Static environmental organs; anatomy review pending |
| 6 | Shared controls/observation, detailed display, rendering evidence, sustained-grasp and data checks, r2 delivery | Appearance, calibrated biomechanics and specialized datasets unfinished |
| 7 | Smoothed physical/display liver, reference-informed original materials, corrected UV/attachment display, qualified parallel native execution, packaged and fresh-extracted acceptance | Synthetic appearance and idealized anatomy; clinical review, calibration and specialized outputs remain pending |
| 8 | Common appearance/landmark refinement and fresh editor/package/extraction verification | Engineering-only; accepted Phase7 native35 inherited; four internal alignment frames; no specialized branch delivered |
| 9 | Revised gallbladder physical/display surface, weighted liver-bed support, original appearance, node velocities and signed jaw reactions | Fresh native35, raw holds and independent geometry; package/extraction checks passed; human visual approval pending |
| 10 | Selectable native FEM and XPBD on the same gallbladder, attachments, controls and cameras | Shipped as a two-mode trainer. Switching modes starts a new session. |
| **11 · Game04** | **Added the XPBD predictor and FEM residual corrector, full-frame signed force for each instrument, and a three-method comparison** | Frozen Win64 build of 18 November 2026. Double-instrument gains and single-instrument reference sensitivity are reported separately. |

## Phase 4 and collision correction

The correction addressed direct curved retreat through contact-feature generation and mapped-state synchronization after rebuild/rollback. The 19-case path/angle/speed matrix adds whole-face and intermediate-state checks while retaining cutting compatibility. Flat and curved endurance each cover 600 simulated seconds and 60 grip cycles. See [PHASE4](PHASE4.md), [collision correction](PHASE4-COLLISION-FIX.md) and [public summaries](verification/phase4-summary.json).

## Phase 5

I introduced original editable anatomy and authoring scripts; the tutor's reference packages and patient images are not distributed here. Gallbladder volume FEM, neck constraints and compliant liver-bed connections support small coordinated two-grasper traction, release and replay. Short paired image/geometry exports establish basic output readiness. Modeling existed at this stage; final visual realism did not. See [PHASE5](PHASE5.md) and [results](verification/phase5-summary.json).

## Phase 6

The common foundation improves manual target/stop bounds, material-bound approach presets, observation space, detailed bound display meshes, textures/materials, actual advanced rendering and exact-state exports before the research projects diverge.

Physical work includes sustained bilateral grip, removing numerical contact softening that caused creep, adaptive accepted substeps/contact-cache reconstruction, static-liver jaw admission and guarded replay. The native suite contains 35 cases, including 15 long holds and 50 continuous cycles. The r2 editor/package/fresh-extraction runs retain both grasps during 2 mm per-tool traction, release, record/replay and export 24 stereo frames.

[Status and r2 correction](STATUS.md), [technical scope](PHASE6.md), [acceptance requirements](../Scripts/Phase6/acceptance-spec.json) and [recorded results](verification/phase6-summary.json) distinguish intended gates from completed tests.

## Phase 7

The Phase 6 baseline remains fixed. The new physical liver and corresponding display were requalified with the complete 35-case native suite, sustained-grasp and independent geometry checks. Original appearance changes soften angular contours and vessel marks, revise regional tissue colour and fat detail, and preserve explicit geometry/normal/ID correspondence. Strict replay compares stable requested/effective execution settings while retaining transient SOFA fields as diagnostics.

The local package and a fresh ZIP extraction both passed actual interaction, replay, rendering and 24-frame stereo checks. The fresh extraction measured 59.65 FPS and 0.9757 simulated seconds per live wall second. See [the Phase 7 scope](PHASE7.md) and [exact results](verification/phase7-summary.json). These engineering gates do not imply surgical photorealism, calibrated tissue forces or clinician-approved anatomy.

## Phase 8

Original multiscale tissue maps, a short-distance subsurface profile and curved non-contact neck landmarks refine the common scene. Local engineering delivery passed on 28 October 2026; [exact Phase8 results](verification/phase8-summary.json) bind the ZIP and fresh extraction. Fresh-extracted 1920x1080 measurements: **59.31 FPS**, **17.303 ms frame P95**, **84.14 ms local input P95**, and **0.9729 simulated seconds per live wall second**. Engineering-only; appearance remains synthetic and clinical/anatomy review remains pending. The exact accepted Phase7 35-case native qualification is inherited, not rerun as Phase8. Four frozen stereo frames are internal alignment regressions. No specialized Project1/Project2 branch development, research sequences or teammate-reader integration is delivered. See [scope](PHASE8.md) and [branch responsibilities](PHASE8-BRANCH-BOUNDARY.md).

## Phase 9

The changed gallbladder wall has 724 physical nodes and 2,160 tetrahedra; its
92,160-triangle display follows accepted physical states within a recorded
0.12 mm reconstruction bound. Revised contour, shading normals, regional
appearance and surrounding tissue reduce the conspicuous angular lower edge.
Grey near views retain shallow curvature bands for human review.

New state fields expose actual node velocities and signed world-coordinate
per-jaw contact reactions, with explicit units and last-accepted-substep
validity. The older sum of contact-force magnitudes remains distinct.

This physical change received fresh qualification: 35 native cases, all 62,958
states of 15 sustained holds, 26 reference/matrix/nominal geometry audits and
full endurance contact/liver checks. Actual packaged and fresh-extracted runs
passed eight independent capture audits each. Fresh extraction measured
56.09 FPS and a 0.954748 simulation/wall ratio. Four paired frames are internal
correspondence checks. See [scope](PHASE9.md), [exact results](verification/phase9-summary.json)
and [the physical-output contract](../Physics/README-Phase9-Output.md).

Engineering verification and local packaging are complete. Human visual and
interaction approval remain pending; clinical calibration, suturing, full organ
dissection and the research projects' specialized branches are not delivered.

### From Phase 9 review to the two-mode trainer

The 2 November review build established the revised gallbladder. Subsequent local variants addressed different problems. The `stability-r3` trial retained a failed active progression check. `InteractionRecovery` addressed lost physics feedback and input recovery. The FEM revision targeted native solver and contact performance. `FreeMotion final03` supported retreat and regrasp following ordinary resistance and changed the material response under severe compression. Phase 10 used the FreeMotion baseline. The earlier review's tests apply to its own binary. [Original Phase 9 record](PHASE9.md)

## Phase 10 · two controls on one anatomy

On 11 November 2026 the Win64 trainer offered FEM and XPBD on the same anatomy, instrument geometry and controls. The user selected a solver at startup and returned to the menu after closing the session. These two implementations became the controls for Phase 11.

## Phase 11 · Game04 hybrid

On 18 November 2026 Game04 added a third option. XPBD predicts the node positions under tool contact. The solver evaluates a corotated FEM residual on that prediction, tries a correction and resolves contact before committing the accepted state. Each instrument's signed reaction is integrated across accepted substeps. [Game04 implementation and Chinese technical guide](PHASE11.zh-CN.md)

On the frozen dual-tool trajectory, HYBRID measured 9.532 ms native loaded P95 and XPBD 14.329 ms. At the four-substep reference, HYBRID's dual-tool node error was 80.23% lower than XPBD's. For a single tool, XPBD was faster and HYBRID's node-error reduction changed from 69.53% at the primary reference to 12.68% at four substeps. The archived window runs measured the software input-to-pixel endpoint separately. [Native data](verification/phase11/native-comparison.csv) · [Reference refinement](verification/phase11/time-refinement.csv) · [UE data](verification/phase11/ue-window.csv) · [Original images](images/phase11/README.md)

## Research directions

Visual/anatomical refinement and supervisor review precede each project's distinct scene/output requirements. Basic force/state and image outputs exist; complete downstream datasets do not. Suturing is deferred. See [ROADMAP](ROADMAP.md).
