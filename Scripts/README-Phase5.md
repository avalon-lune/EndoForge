# EndoForge Phase 5 — gallbladder and local abdominal scene

This engineering scene simulates gallbladder deformation, attachment to the liver bed and two-grasper operation. The original Blender models draw on two anatomical models supplied by the instructor and real laparoscopic footage. The distributed assets contain no copies of third-party models or reference photographs. The package includes editable models, generation scripts, native physics code and UE source.

![Actual Phase 5 packaged build running in Unreal Engine](Verification/Capture/phase5-snapshot-001.png)

## Start and try the scene

Extract the entire archive and double-click `StartTrainer.cmd`. The package runs without the UE editor, Blender, Python, the SOFA SDK or physical instruments. Use 64-bit Windows. If the Visual C++ runtime is missing, install `Engine/Extras/Redist/en-us/vc_redist.x64.exe`. The default window is 1920 × 1080 with DirectX 11.

The launcher uses local port `47327`. If the port is busy, the launcher exits and leaves other applications running. Start through the launcher so the game has a physics service. After pressing `F10` or closing the window, wait for the launcher to finish writing native recordings.

**One grasper.** Press `2`, wait for the left grasper to arrive and press `F` to keep the jaws closed. Once the grip is confirmed, briefly press `Ctrl+W` to lift slowly. Watch the gallbladder and its attachment to the liver bed. Press `F` again to release.

**Two graspers.** Reset with `R`. Press `2`, wait for the tool to arrive and press `F`. Repeat with `3` and `F` for the other tool. Confirm both grips. Alternate tools with `C` and lift in increments of roughly 1 mm, keeping the first trial to about 2 mm total per tool. Greater traction or pulling one side far while the other stays still can cause slip. Open and regrasp as needed. Select each tool and press `F` to release, then reset with `R`.

| Action | Control |
|---|---|
| Approach the left or right grasp point | `2` / `3`. Wait for the actual tool to arrive. |
| Switch the active grasper | `C` |
| Latch or release the active grasper | `F`. Each grasper retains its own state. |
| Close temporarily | Hold `Space`. Use `F` to release a latched grasper. |
| Move relative to the view | Arrow keys or right-drag |
| Raise or lower | `W` / `S` or the wheel |
| Move along the shaft or rotate around it | `T` / `G` for translation, `Q` / `E` for roll |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving |
| Reset everything | `R` or `1` |
| Start or stop recording | `F5` resets to a known state when recording begins |
| Start or stop replay | `F6` locks live movement input during playback |
| Save a frozen state and image | `F7` |
| Change view or toggle help | `Tab` / `H` |
| Release both graspers and the mouse | `Esc`, then right-click to resume |
| Exit | `F10` |

## Model and physics

The gallbladder is a closed, thin-walled tetrahedral model with a fixed neck. Elastic links with defined rest lengths attach its dorsal surface to the stationary liver. Unilateral contact and friction transmit traction from the jaws. Material properties, wall thickness, contact and attachment parameters are adjustable engineering values awaiting experimental calibration on real tissue. Recorded forces come from the simulation.

The tests cover local grasp, traction, release and repetition. The liver provides fixed support. The cavity background and omentum provide local visual context. A fully deformable liver, pressure from fluid inside the gallbladder, self-contact, bile flow, bleeding, detachment from the liver bed, arbitrary organ cutting and suturing are outside this phase. Gallbladder contact tests alone cannot establish general collision handling between tools, against the fixed liver or against the surrounding cavity wall. Consult the acceptance reports for the exact paths and metrics tested.

Blender previews may use a subdivision modifier. In UE the gallbladder display surface is bound to the physics boundary. Textures and normal maps add visual detail without altering recorded geometric curvature. The instructor or a clinician still needs to review the anatomy, biliary and vascular landmarks and liver bed. Engineering checks cannot establish clinical validity.

## Recordings and data samples

`Logs/` contains application logs. `Sessions/` stores native actions and states. The game log gives the paths for UE snapshots and displayed state records. Each state carries the model identity, version and asset fingerprint. Replay requires the original model and configuration. Normal shutdown waits for pending writes. Recordings interrupted by forced termination cannot serve as complete replay evidence.

The numerical replay criterion requires a per-frame node RMS deviation of at most 0.5 mm across five runs with matching grip and release events. Floating-point accumulation and friction iterations can differ slightly between physics processes. Load-adaptive closure near a threshold can also differ by one update. Bitwise equality and identical forces are therefore outside the guarantee. The reports include measured RMS, maximum single-node deviation and contact-force differences.

The acceptance export contains two short stereo sequences. Each has at least 12 distinct time states at 640 × 512 pixels per eye. Each left/right pair comes from a single frozen display state. It includes the geometry used for rendering, camera parameters, camera Z depth in millimeters, world-space geometric normals, object IDs and a validity mask. Raw `.npy` files preserve floating-point values. Depth runs along the camera Z axis. Geometric normals come from the mesh and exclude normal-map shading detail. Validity masks exclude background and unstable edges. The audit also reports the fraction of valid pixels.

These samples exercise the data interfaces. The full research dataset requested by the instructor remains future work, including paired specular and specular-free images, curvature, material-point tracking, physical optical calibration, transparent and refractive paths, motion exposure and a dedicated intestinal lumen scene.

```powershell
# Load earlier actions. Press F6 in the trainer for native validation and replay.
& .\StartTrainer.ps1 -ReplayRecording 'C:\MySessions\session-actions.json'
# Run the in-application input checks and stereo export.
& .\StartTrainer.ps1 -LapPhase5Test -LapAutoExit -LapCaptureDir 'C:\Temp\EndoForgePhase5'
```

## Files and evidence

- `Assets/Phase5/EndoForge_Anatomy.blend` is the editable original model.
- `Assets/Phase5/physics-mesh.json` and `scene.json` define the physics, scene and materials.
- `Assets/Phase5/README.md` documents provenance, scale, regions and rebuilding.
- `Source/Physics/` and `Source/Prototype/LapTrainer/` contain the native service and UE project in the original relative layout. Rebuild scripts use `Source/Assets/Phase5/`.
- `Source/Scripts/BlenderPhase5/` and `Source/Scripts/Phase5/` contain modeling, assembly and independent verification tools.
- `Verification/` indexes this delivery's completed tests and evidence. The JSON reports give the authoritative results.
- `phase5-build-receipt.json` and `package-manifest.json` identify the build, source, assets and distributed files.
- `Source/Dependencies/` and `Physics/licenses/` contain matching SOFA source and third-party licenses.

The first four deliveries and the Phase 4 collision fix remain separate. The local Phase 5 delivery alone does not establish that a GitHub upload took place.
