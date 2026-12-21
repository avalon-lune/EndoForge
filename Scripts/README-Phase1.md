# LapTrainer Phase 1 test package

Use this engineering prototype to test how Unreal Engine 5 and SOFA handle grasp, traction and release of soft tissue. The material parameters have yet to be calibrated against physical samples. Do not use this prototype for clinical decisions or to certify proficiency.

## Start and exit

1. Extract the entire archive to a writable local folder. Keep the `Engine`, `LapTrainer` and `Physics` directories in place.
2. Double-click `StartTrainer.cmd`. The launcher starts the local SOFA service before opening the Unreal Engine (UE) window.
3. Wait for the physics connection indicator. You can run the package without the UE editor, Blender or physical instruments.
4. Press `F10` or close the window. The launcher stops the physics service it started.

This DirectX 11 build requires 64-bit Windows, a compatible graphics driver and the Microsoft Visual C++ runtime. If Windows reports a missing runtime, run `Engine/Extras/Redist/en-us/vc_redist.x64.exe` from the package.

Opening `LapTrainer.exe` directly skips physics startup. Run only one instance at a time. The service listens exclusively on the loopback address `127.0.0.1` and requires TCP port `47321`.

## Keyboard and mouse

| Action | Control |
|---|---|
| Move the tip parallel to the tissue | Right-drag or use the arrow keys |
| Raise or lower the tip | `W` / `S` or the mouse wheel |
| Close and hold the jaws | Hold `Space` and release it to open the jaws |
| Rotate the grasper | `Q` / `E` |
| Move faster | Hold left `Shift` |
| Reset the exercise | `R` |
| Cycle through three camera views | `Tab` |
| Toggle help | `H` |
| Release the mouse | `Esc`, then right-click in the viewport to recapture |
| Exit | `F10` |

## Try a first grasp

1. At startup or after `R`, the tip is about 22 mm (2.2 cm) high. The tissue surface is about 12 mm (1.2 cm) high.
2. Keep the jaws open. Press `S` or scroll down until the tip is near 12 mm.
3. Hold `Space` to close the jaws. Once the display confirms a grasp, keep holding `Space` and press `W` to lift. Watch how the tissue deforms.
4. Release `Space` to see the tissue recoil. Use `R` to reset and `Tab` to change views.

Approach the tissue before closing the jaws. The proximity test runs once on closure. If you lower the tip while already holding `Space`, release the key and close the jaws again.

## Physics and limits

- A compliant constraint captures tissue within roughly 8 mm of the tip. The model omits full jaw-surface collision and friction.
- SOFA solves the tetrahedral finite element model in real time with gravity disabled. The material values are uncalibrated.
- The grasp releases automatically when traction exceeds 35 mm of travel. Open and close the jaws again to regrasp.
- This version excludes cutting, suturing, physical instrument input and active force feedback.

## Logs and troubleshooting

- The `Logs` folder contains separate timestamped launcher, SOFA and UE logs for each run.
- If port `47321` is in use, close the earlier training session. The launcher leaves other processes alone.
- If SOFA fails to become ready or exits unexpectedly, the launcher reports the error and keeps the logs. A static scene alone cannot confirm that physics is running.
- When reporting a problem, include your steps, a screenshot and the logs from that session. The prototype's material values and measurements are for engineering diagnostics only.

## Automated checks

Run the scripted tool trajectory (AutoDemo) in PowerShell.

```powershell
& .\StartTrainer.ps1 -LapAutoDemo -LapAutoExit -LapCaptureDir 'C:\Temp\LapTrainerCaptures'
```

AutoDemo directly drives a predefined path and saves screenshots of the SOFA response through grasp, traction, release and reset.

Use KeyTest to exercise the normal keyboard input path.

```powershell
& .\StartTrainer.ps1 -LapKeyTest -LapAutoExit -LapCaptureDir 'C:\Temp\LapTrainerKeyTest'
```

KeyTest injects events through the UE PlayerController so the normal interaction code reads the key states. Select one automated mode per run or omit both options for manual control. Physical keyboard and mouse usability and clinical validity require separate evaluation.

The [Verification directory](Verification/) contains the packaged results and screenshots. Retests write new screenshots to `-LapCaptureDir` and logs to `Logs`.

## Dependencies and source

- Unreal Engine 5.7.4 handles graphics and interaction.
- A local native C++ service loads the required SOFA 26.06.00 components dynamically.
- `Source/Physics` contains the project's physics service, dependency download and build scripts, dependency list and network tests.
- `Source/LapTrainer` contains the UE project file (`.uproject`), `Config`, `Content`, `Source` and `Scripts`. Regenerable build caches are omitted. The workspace project lives under `Prototype/LapTrainer`.
- Extract `Source/Dependencies/sofa-v26.06.00-source.zip` to inspect the matching upstream source and licenses. Rebuilding requires UE 5.7.4, the Visual Studio C++ toolchain and the dependencies in the physics build instructions. Packaged runs need none of these development tools.
- See `Licenses` and `Physics` for third-party notices and the [upstream SOFA source](https://github.com/sofa-framework/sofa/tree/v26.06.00) for this version.
- `package-manifest.json` records file sizes and SHA-256 hashes at assembly time. It excludes logs created during subsequent runs.
