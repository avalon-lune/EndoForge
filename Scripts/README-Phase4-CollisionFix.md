# EndoForge Phase 4 — collision fix and expanded verification

This revision improves grasper contact with the flat and curved specimens. It retests straight withdrawal from inside the curved specimen and adds combinations of angles, speeds and paths. Gallbladder anatomy, cavity modeling and suturing remain outside scope. The original deliveries in `output/Phase1/` through `output/Phase4/` remain intact. The fix has a separate `output/Phase4-CollisionFix/` directory.

The final build passed the native, protocol and packaged interaction checks below. The external `archive-relocation-verification.json` report records a separate run after fresh extraction and identifies the tested ZIP by SHA-256.

The fix adds missing tissue and jaw edge contacts, corrects contact feature filtering and updates the collision surface promptly after state restoration, including rebuilds following a cut. Contact and friction still determine the grasp. Closure feedback retains its original parameters. The tests also recheck grasper hold during two-tool cutting. See `Source/docs/PHASE4-COLLISION-FIX.md` for implementation details, final parameters and acceptance criteria.

## Start and control the trainer

Extract the complete archive and double-click `StartTrainer.cmd`. The packaged build runs without the UE editor, Blender, Python, the full SOFA SDK or physical instruments. It targets 64-bit Windows and DirectX 11. If needed, install the Visual C++ runtime from `Engine/Extras/Redist/en-us/vc_redist.x64.exe`.

The service uses `127.0.0.1:47325`. If the port is busy, the launcher exits and leaves other processes alone. Use the launcher so the service starts with the game. Wait for the launcher to exit normally before moving session files.

| Action | Control |
|---|---|
| Switch between grasper and scissors | `C` |
| Close or open | Hold or release `Space` |
| Latch or release the grasper | `F` |
| Move horizontally | Arrow keys or right-drag |
| Raise or lower | `W` / `S` or the wheel |
| Insert or retract along the shaft | `T` / `G` |
| Roll about the shaft | `Q` / `E` |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving |
| Reset everything | `R` |
| Select the grasper or scissors ready position | `2` / `3` |
| Select flat or curved specimen | `4` / `5` |
| Start or stop recording actions | `F5` resets the scene when recording begins |
| Start or stop replay | `F6` |
| Capture a frozen snapshot | `F7` saves JSON and PNG files |
| Change view or toggle help | `Tab` / `H` |
| Release instruments and mouse | `Esc` |
| Exit | `F10` |

Both instruments and mesh-edge cutting remain available. The roughly 5 mm physics mesh limits the precision of cuts. For full recording, replay and snapshot instructions, see `Source/Scripts/README-Phase4.md`. Its curved withdrawal restriction describes the original build. This guide and `Source/docs/PHASE4-COLLISION-FIX.md` define the revised limits.

## Verification scope

One straight withdrawal path in the original curved specimen produced about **0.4928 mm** of node penetration into the jaws. The original procedure restricted users to a raised return curve. The revised regression test retains the failing straight path. Acceptance requires the original path, unchanged thresholds and all required frames, including any that fail.

The suite retains 600 seconds of continuous simulation on each specimen, five trajectory replays, native, TCP and UE protocol checks, two-tool and cutting compatibility, packaged interaction and a fresh extraction test. New collision cases and per-step geometry evidence are in `Verification/collision/`. Consult the JSON reports and technical guide for complete results and coverage.

The 19 prescribed trajectories cover roll angles of 60°, 75°, 90°, 105° and 120°, nominal speeds of 6, 12 and 18 mm/s, and straight, diagonal, piecewise linear, tangential, out-and-back and vertical withdrawals. The tests check actual instrument angles, movement and the straight return path to detect relabeling, stationary tools and hidden detours. The matrix covers a subset of possible angles, speeds and paths. Oblique grasps may hold or slip. The tool must release and regrasp correctly in either case.

The existing sampled-node limit is **0.15 mm**. Node samples leave triangle interiors between the 5 mm grid points unchecked, so the fix also requires independent surface checks. These finite tests cannot establish collision coverage for arbitrary motion, continuous surfaces or self-contact. Tissue experiments have yet to calibrate material, contact and cutting parameters.

| Final build check | Measured outcome |
|---|---|
| Added collision cases | 19/19 passed across 7,406 output frames including initial frames and 22,161 interpolated samples. Maximum measured penetration was 0 mm at nodes, over whole triangles and in interpolated geometry. |
| Native core and replay | 46/46 passed. Maximum node RMS error was 0 across five repeats each for flat and curved trajectories. All four sets of physics and collision state vectors had zero error after an actual cut. |
| Flat and curved endurance | Each specimen completed 600 simulated seconds, 18,000 steps and 60 successful grasp cycles. Each passed 9/9 checks with zero guard events. |
| Protocol and cutting compatibility | Phase 4 TCP passed 20/20. Phase 3 passed 19/19 native, 19/19 TCP and 17/17 UE input checks. Both phases passed the UE atomic protocol test. |
| Packaged interaction | 22/22 passed. The straight withdrawal on the curved specimen covered 39.309 mm. Displayed states had zero node penetration and zero guard events. |
| Supplemental configuration | The curved specimen with two fixed rear rows and a Young's modulus of 30,000 Pa passed 8/8 checks. All 100 fixed nodes had zero error. Coverage was limited to a short grasp, pull and release. |

The packaged run saved 12 interaction images, three pairs of frozen screenshots and states, and 726 telemetry samples. The session's 95th-percentile physics step took 40.633 ms while another native regression job ran in parallel. This run cannot establish dedicated-machine performance or hard real-time operation. Zeroes apply only to the stated tests and geometric measures.

`Verification/diagnostics/legacy-collision/` contains the original failure for comparison. In this reproduction, the old package supplied 329 states with step 1 missing. Independent measurements found about 0.479091 mm of node penetration and 0.700000 mm of triangle penetration. These diagnostic results are excluded from the fix's passing evidence.

## Recordings and delivery evidence

`Logs/` contains runtime logs and `Sessions/` holds the native recordings for this launch. Normal shutdown waits for writes to finish. A forced shutdown can leave incomplete records. Frozen snapshots pair physics state, display mesh and camera. Full video, depth and segmentation dataset export falls outside this check.

**Replay of older recordings.** The fixed build can load action files from the original version. The revised contact model can produce different deformation and loads from the same commands. To reproduce a previous path exactly, use the package that recorded it. Running old actions through the new model creates a new simulation. Separate repeatability tests cover recordings made and replayed within this build.

Tool-to-tool and shaft collisions, tissue self-contact and contact between tissues remain outside this implementation. Closure feedback values are simulation control parameters. They give no measured handle force or recommended clinical grip force.

`Verification/verification-record.md` indexes the checks. `verification-summary.json` summarizes the results and `package-manifest.json` records each distributed file's size and SHA-256 hash. The fresh-extraction report at `output/Phase4-CollisionFix/archive-relocation-verification.json` stays outside the ZIP to avoid a circular hash dependency.

`Source/` contains the project and matching dependency source. `Licenses/` and `Physics/licenses/` retain third-party notices. The full file lists, sizes and SHA-256 hashes of the first four deliveries must match the pre-change baseline. This local delivery alone does not establish that GitHub has been updated or a Release published.
