# EndoForge Phase 4 — deformation, curved specimens, replay and state capture

Phase 4 tests the deformation system in preparation for a local gallbladder scene and paired video and geometry data. It retains both instruments and adds flat and curved specimens. The curved specimen is a simple test surface with no anatomical claim. Material and contact parameters remain uncalibrated against real tissue. Suturing is outside this phase.

## Start and exit

Extract the entire archive and double-click `StartTrainer.cmd`. The packaged build runs without the UE editor, Blender, Python, the full SOFA SDK or physical instruments. It targets 64-bit Windows and DirectX 11. If the Visual C++ runtime is missing, run `Engine/Extras/Redist/en-us/vc_redist.x64.exe`.

The service uses `127.0.0.1:47325`. If the port is busy, the launcher exits and leaves other processes alone. Press `F10` or close the window to end the session. The launcher then stops the physics process it created. Always use the launcher so that the service starts alongside the game.

## Controls

| Action | Control |
|---|---|
| Switch between grasper and scissors | `C` |
| Close or open the active tool | Hold or release `Space` |
| Latch or release the grasper | `F` toggles the latch with the grasper selected. With scissors selected it can only release an existing hold. |
| Move horizontally | Arrow keys or right-drag. Directions follow the camera. |
| Raise or lower | `W` / `S` or the wheel |
| Insert or retract along the shaft | `T` / `G` |
| Roll about the shaft | `Q` / `E` |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving |
| Reset everything | `R` |
| Move to the grasp preset | `2`. Wait for the tool to arrive before closing. |
| Move the scissors to the ready position | `3` preserves the tissue state |
| Select flat or curved specimen | `4` / `5`. Switching resets the scene. |
| Start or stop recording actions | `F5`. Starting resets the scene to a known state. |
| Start or stop replay | `F6`. Replay resets to the recorded initial configuration. |
| Capture a frozen snapshot | `F7` saves matching JSON and PNG files |
| Change view or toggle help | `Tab` / `H` |
| Release instruments and mouse | `Esc` |
| Exit | `F10` |

## Try both specimens and replay a session

1. Press `4` for the flat specimen, press `2` and wait for the instrument to reach the grasp preset.
2. Guide the free edge between the jaws. Press `F` to hold them closed. Once the grip is confirmed, pull slowly with `Ctrl+W` and release with `F`.
3. Press `5` to select the curved specimen and repeat the grasp, pull and release.
4. Press `F5` to start recording from reset, perform a sequence and press `F5` again to stop. Press `F6` to replay. Leave the movement keys alone during replay.
5. Press `F7` to inspect how the captured image corresponds to geometry and camera data. The replay and snapshot checks cover individual states. Complete video, depth and segmentation dataset export remains future work. A recording can replay at most 180,000 simulation steps (100 minutes of simulated time). Split longer sessions into multiple recordings.

Cutting follows edges in the roughly 5 mm physics mesh. Each complete closure can commit at most one cut batch. Reopen the scissors and lift clear of the tissue before moving to the next site. Avoid dragging a closed tool sideways through the tissue. The mesh limits the precision of organ cutting.

### Approach and withdraw on the curved specimen

Enter from the free front edge and follow the arch toward the interior grasp point. After grasping and lifting, hold that height while the jaws open fully. Retrace the raised curve to the free edge, then return to the initial position. A direct line from the interior to the start would pass through the arch.

The test confirmed that the interior grasp and lift worked. The direct withdrawal diagnostic measured about **0.4928 mm** of physics-node penetration into the jaws. A 450-state check instead entered from the free edge, followed the arch, grasped, lifted 4 mm, opened fully at that height and withdrew along the raised curve. The measured node penetration on this path was zero. Final acceptance also checks the matching binary and the full evidence set. This single path gives limited collision coverage.

The Phase 4 acceptance limit is **0.15 mm of penetration at sampled physics nodes** inside the jaw boxes. It leaves open the possibility of intersections across triangle interiors between nodes spaced 5 mm apart. The passing test applies only to the specified maneuvers. Broader collision coverage requires additional work.

## Recordings and evidence

`Logs/` contains startup and runtime logs. `Sessions/` holds the native recordings for this launch. Normal shutdown waits for the native service to finish writing. Wait for the launcher to exit before moving files. If the launcher reports a forced shutdown, treat unfinished recordings as incomplete. The game log gives the precise locations of UE sessions and snapshots.

Native recordings contain actions, full states and configuration metadata. UE presentation records add the camera and the displayed state identity. The recorded forces describe model states and lack physical calibration.

`Verification/` contains a continuous 600-second simulation for each specimen, five repeated trajectory comparisons, native and TCP regression tests, UE input and snapshot projection checks, standalone package runs, screenshots and session records. The JSON reports give the results and measurements. See `Verification/verification-record.md` for the evidence index. The separate report at `output/Phase4/archive-relocation-verification.json` covers a run after extracting the ZIP to a new directory.

```powershell
& .\StartTrainer.ps1 -Specimen curved
# Load saved actions on a fresh launch, then press F6 in the trainer.
& .\StartTrainer.ps1 -ReplayRecording 'C:\MySessions\session-123-actions.json'
& .\StartTrainer.ps1 -LapPhase4Test -LapAutoExit -LapCaptureDir 'C:\Temp\EndoForgePhase4'
```

Completing Phase 4 meets the stated engineering criteria for the deformation system. Gallbladder attachment to surrounding tissue, alignment of final artwork with the physics surface, tuning against reference footage and scene-specific tissue contact remain future work. Clinical validity, hard real-time performance and physical force feedback remain unverified.

## Source and integrity

`Source/Physics/` contains native code, configuration and tests. `Source/LapTrainer/` holds the UE project and assets. `Source/Scripts/` contains assembly and acceptance tools. `Source/docs/PHASE4.md` provides technical details. `Source/Dependencies/` retains the matching SOFA source. Third-party notices are in `Licenses/` and `Physics/licenses/`. The file sizes and SHA-256 hashes in `package-manifest.json` exclude files created at runtime.

The local delivery directories for Phases 1, 2 and 3 remain intact. A local Phase 4 delivery alone does not establish that GitHub has been updated or a Release published.
