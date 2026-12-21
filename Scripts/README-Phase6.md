# EndoForge Phase 6 — shared simulation and rendering improvements

Phase 6 develops the controls, scene, rendering and data interfaces shared by Projects 1 and 2 before they branch. The gallbladder, liver and surrounding abdominal scene remain the test environment. Dedicated intestinal lumen modeling, the full specular highlight dataset and suturing have yet to begin. Consult `Verification/verification-index.json` and `phase6-final-verification.json` in the delivery directory for the checks that passed and the measured values. A successful launch alone cannot establish acceptance.

## Start and exit

Extract the complete archive and double-click `StartTrainer.cmd`. The package runs with a keyboard and mouse, without physical instruments, the UE editor, Blender, Python or the SOFA SDK. Use 64-bit Windows and a GPU and driver supporting DirectX 12, Shader Model 6 (SM6) and hardware ray tracing. The acceptance machine used an RTX 5080. Other machines may achieve different frame rates.

The default resolution is 1920 × 1080 with DirectX 12. If needed, install the Visual C++ runtime from `Engine/Extras/Redist/en-us/vc_redist.x64.exe`. The launcher uses local port `47329` and exits if the port is busy, leaving other processes alone. Start through the launcher so the physics service runs with the game.

A startup message indicates scene preparation. Instrument controls become available once preparation completes. Normal and acceptance runs follow the same sequence. You can press `F10` during preparation. If the display reports a timeout after 90 seconds, close the application and restart it.

After closing the window or pressing `F10`, wait for the launcher to finish writing physics records. The run report measures initial preparation separately. It retains slow frames after startup in the corresponding performance statistics without filtering by frame rate. A new view or export mode may still require additional preparation.

## Keyboard and mouse

| Action | Control |
|---|---|
| Approach the left or right grasp point | `2` / `3` |
| Switch the active grasper | `C` |
| Latch or release the active grasper | `F` |
| Close temporarily | Hold `Space`. Use `F` to release a latched grasper. |
| Move relative to the view | Arrow keys or right-drag |
| Raise or lower | `W` / `S` or the wheel |
| Insert or retract along the shaft, or roll | `T` / `G` for translation, `Q` / `E` for roll |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving |
| Reset everything | `R` or `1` |
| Start or stop recording | `F5` returns to a known state when recording begins |
| Start or stop replay | `F6` locks live movement during playback |
| Save a frozen state and image | `F7` |
| Change view or toggle help | `Tab` / `H` |
| Orbit the camera | Drag with the middle mouse button |
| Zoom out or in | `PageDown` / `PageUp` |
| Restore the camera | `Home` |
| Release both graspers and the mouse | `Esc`, then right-click to resume |
| Exit | `F10` |

Reset, press `2` and then `F` to grasp with one tool. Watch the contact state as you apply a small pull, then release. For two-tool operation, switch with `C`. Each grasper maintains its own closure state. The grasp relies on friction and may slip under excessive traction for the current grip and tissue state. Open, reposition and regrasp if this happens.

Pressing `2` or `3` computes a ready target once from the latest accepted tissue deformation. The target stays fixed during that approach. This lets the second grasper aim at tissue displaced by the first. Subsequent motion, closure and traction depend on input and frictional contact. The report `phase6-ready-targets.json` records the basis for the selected targets.

## Scene, rendering and physics

Phase 6 uses separate display and physics meshes. See the asset documentation and acceptance reports for mesh sizes, surface binding, contact deviations, spatial layout and materials. Display detail can increase without refining every physics element. Polygon count alone cannot validate clinical anatomy or tissue properties. The numerical model supplies the recorded forces.

Verification must establish which features ran in practice, including D3D12, SM6, Lumen global illumination and reflections, hardware ray tracing and high-quality close-range shadows. Configuration flags alone are insufficient. Captures compare one frozen state with all features enabled and with global illumination, reflections and shadows disabled individually. A repeat with all features enabled estimates temporal residuals.

Display frame rate and physics progress are reported separately. Input response runs from a local keyboard or mouse event through native physics acceptance and return to UE. It excludes external measurement of hardware motion to light emitted by the display. Time spent frozen for rendering captures is excluded from continuous physics speed.

The existing SparseLDL solver uses its four-thread independent-row option to accelerate inverse matrix products. Material values, time step and contact thresholds retain their previous definitions. Numerical equivalence, the full regression suite and runtime speed are recorded separately against the corresponding binary.

### Grip and contact checks

Closure locks at the current jaw angle when the normal contact force on each inner face reaches 0.03 N. Frictional contact then determines whether the tissue holds or slips. This is an engineering threshold for grip detection with no clinical calibration. After an open command, the display indicates release only when the jaws have actually separated and contact has cleared. The liver boundary can obstruct opening. Withdraw first if necessary.

In addition to 20 existing regressions, the suite adds 15 long holds. Each grasper runs at its nominal pose and at independent ±0.1 mm offsets along each of three axes. A two-grasper pull completes the set. Each case includes a 60-second hold, traction, another 60-second hold, retraction while closed and release. The records preserve per-step state, angular speed, force, contact and numerical health checks. Independent whole-surface geometry checks cover the nominal left, right and two-grasper long holds. The offset trajectories have no additional independent whole-surface audit.

The contact solver records convergence error and physics substeps for each step. The extra numerical softening that caused slow drift during sustained grasps has been removed. Excessive tissue displacement in one step or insufficient contact convergence causes the solver to restore the saved state, rebuild contact caches and retry with smaller substeps. If retries fail, physics stops until reset. Geometric motion limits imposed by the liver are excluded from measured reaction forces.

Check the individual reports before assuming support for general self-contact, interactions between all abdominal organs, a deformable liver, blood or bile, detachment from the liver bed, organ cutting or suturing. Tests on selected paths cannot rule out penetration during arbitrary motion.

## Replay and sample data

`Logs/` stores application logs. `Sessions/` holds native actions and states. Replay requires matching model, material and configuration identities. Acceptance compares node errors and event agreement. Different processes may produce small numerical differences.

The stereo samples share one frozen state per image pair. Each frame includes RGB, camera Z depth in millimeters, world-space geometric normals, object IDs, a validity mask, the triangles used for rendering and camera parameters. Depth measures displacement along the optical axis. Geometric normals exclude material normal maps. Edge and invalid-pixel rules must be explicit and independent of error magnitude.

The higher-resolution surface actually displayed at runtime must correspond to the exported geometry. Material, lighting, exposure and temporal settings accompany the samples. An independent geometry audit verifies depth, normals and object IDs. These shared interface samples cover only a small part of the two research datasets.

```powershell
& .\StartTrainer.ps1 -ReplayRecording 'C:\MySessions\session-actions.json'
& .\StartTrainer.ps1 -LapPhase6Test -LapAutoExit -LapCaptureDir 'C:\Temp\EndoForgePhase6'
```

## Files

- `Assets/Phase6/` contains editable Blender models, physics definitions, scene and material assets. See the directory guide for filenames.
- `Source/Physics/` and `Source/Prototype/LapTrainer/` contain the matching physics and UE projects.
- `Source/Scripts/Phase6/` contains preservation, assembly, independent verification and archive tools. The basic geometry audit reuses the public implementation in `Source/Scripts/Phase5/`.
- `Verification/` contains test results, a raw evidence index, screenshots and basic stereo samples.
- `phase6-build-receipt.json` and `package-manifest.json` identify build inputs and distributed files.
- `Source/Dependencies/` and `Physics/licenses/` contain matching SOFA source and third-party licenses.

The first five deliveries and the instructor's `source/` reference materials remain separate. The local delivery alone does not establish that a GitHub upload took place.
