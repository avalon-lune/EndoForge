# LapTrainer Phase 2 test package

This laparoscopic training prototype pairs Unreal Engine 5.7.4 with SOFA 26.06.00. It models a detailed instrument and a deformable practice pad. Organ anatomy and realistic endoscopic imagery remain future work. Phase 2 has its own `output/Phase2` directory. The Phase 1 delivery remains in `output/Phase1`. Material and contact parameters still require physical calibration and clinician review.

## Start and exit

1. Extract the complete archive to a writable local folder. Keep `Engine`, `LapTrainer`, `Physics` and `Source` in place.
2. Double-click `StartTrainer.cmd` and wait for the local SOFA service and UE window.
3. Control the virtual instrument with a keyboard and mouse. The package runs without the UE editor, Blender or physical instruments.
4. Press `F10` or close the window. The launcher stops only the physics service it started.

This build uses 64-bit Windows and DirectX 11. If the Visual C++ runtime is missing, run `Engine/Extras/Redist/en-us/vc_redist.x64.exe`. Run one Phase 2 instance at a time. Its service requires `127.0.0.1:47322`. Phase 1 uses `47321`. If another process is listening on the Phase 2 port, the launcher reports the conflict and leaves that process running.

## Try a first grasp, pull and release

1. Wait for the physics connection and press `2` for the front-edge preset. This resets the tissue, positions the open jaws just outside the front edge of the pad and sets instrument roll to 90°.
2. Use `Tab` to select the overhead view. Maintain the current height and use `Ctrl` with the arrow keys to move slowly inward about 9 mm. Guide the free edge between the jaws. The arrow keys follow the camera view, so their directions change relative to the world X and Y axes.
3. Pause for about 1 second, then hold `Space` for at least 1.6 seconds and wait for `GRIP`. Each inner jaw face must touch the tissue. Closing both jaws on the top surface alone may fail to capture it.
4. Keep holding `Space` and use `Ctrl+W` to lift slowly by 5–8 mm. Watch the pad deform with the jaws. Start with a small pull. Further traction may trigger `SLIDING` and eventually cause the tissue to slip free.
5. Release `Space` and observe the recoil. After a slip, let go of `Space` and allow the jaws to open before trying again. Press `2` to repeat the front-edge exercise or `R` to return to the normal start position.

The front-edge sequence has passed the UE software input test. Hands-on testing still needs to assess mouse feel and ease of use. The Phase 2 automated check below reproduces the full capture sequence.

| Action | Control |
|---|---|
| Move the tip horizontally | Right-drag or use the arrow keys. Motion follows the camera view and leaves height unchanged. |
| Raise or lower the tip | `W` / `S` or the wheel, about 1.8 mm per detent |
| Insert or retract along the shaft | `T` / `G` |
| Roll about the shaft | `Q` / `E` |
| Close or open the jaws | Hold or release `Space` |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving. The physics service still limits actual speed. |
| Select surface contact or front-edge grasp | `1` / `2`. Both reset the tissue and open the jaws. |
| Reset | `R` |
| Cycle through endoscopic, overhead, side and jaw close-up views | `Tab` |
| Toggle help or release the mouse | `H` / `Esc`. Right-click to recapture. |
| Exit | `F10` or close the window |

## Physics and limits

- SOFA simulates a 120 × 80 × 12 mm pad with 351 nodes and 1,152 tetrahedra. The 39 nodes along the back edge are fixed. UE renders the tissue and jaws at the returned positions.
- The corotational linear elastic model uses a Young's modulus of 3,500 Pa, a Poisson ratio of 0.35 and a total mass of 0.1152 kg. Gravity is disabled. The material is homogeneous and isotropic with numerical damping. It omits tissue viscoelasticity, anisotropy and near-incompressibility.
- Native SOFA contact and Coulomb friction constraints couple the two jaws to the pad. The friction coefficient is 0.65. A stationary triangulated plane supports the pad on the tray through the same constraint system. The contact solve determines grip and slip. The Phase 1 proximity spring is disabled.
- Physics uses a fixed `1/30 s` step scheduled against wall time. Rendering runs independently with a 60 FPS target. Some solves can exceed 33.33 ms under load. The results in `Verification` describe the measured runs and provide no hard real-time or force-feedback rate guarantee.
- The shaft pivots about a fixed entry point. Insertion ranges from 120 to 300 mm, the angular cone is limited to 32° and actual speed is capped at 20 mm/s. The orange target can lead the tip when constraints prevent the instrument from reaching its commanded pose.
- Closure pauses when opposing inner faces make contact and total jaw load exceeds 0.5 N. This engineering control rule rejects cases where both faces touch the same top surface. Further traction can cause slip and loss of grip. Reopen before regrasping.

Each jaw has a segmented box collision envelope 14.5 mm long, 2.5 mm wide and 1.4 mm thick. Visible bevels, recessed teeth and shallow grooves fit inside that envelope. A 0.4 mm contact separation offset can leave small visible gaps. Subdivision smooths the display surface without refining the physics mesh. Collision testing covers the two jaws only. The model excludes full-shaft collision, tissue self-contact, cutting, suturing, tearing, bleeding, fluids and force feedback.

The solver rejects a candidate step and rolls back if total contact load exceeds 2 N, sampled overlap exceeds 2 mm or an element's volume ratio drops below 0.08. Contact overload opens the jaws. A mesh quality fault stops the simulation until reset. Release `Space` when a guard triggers, then press `R` if necessary. These numerical stability limits have no established relation to tissue injury or clinical safety. The service also stops motion and opens the jaws on disconnect or after 0.5 seconds without valid control input.

## Appearance

The pad uses procedural color variation, fine fibers, wet-surface roughness and a low-amplitude normal map. The instrument has brushed surgical steel and a dark insulating sleeve. The tray and the pad backing have separate materials.

Textures and microdetail affect shading only. They leave vertex positions, tissue mechanics and jaw collision unchanged and contain no patient imagery or pathology data.

## Automated checks and logs

Run the Phase 2 acceptance test from PowerShell.

```powershell
& .\StartTrainer.ps1 -LapPhase2Test -LapAutoExit -LapCaptureDir 'C:\Temp\LapTrainerPhase2'
```

The packaged [Verification directory](Verification/) records the actual steps, acceptance criteria and results. New logs go to `Logs` and screenshots go to `-LapCaptureDir`. Automated checks leave physical keyboard and mouse usability and clinical validity unassessed.

The trainer also writes a session CSV at about 10 Hz, usually under `LapTrainer/Saved/Sessions`. Filenames begin with `session-` and include a UTC timestamp and unique ID. Search the game log for `LAP_SESSION telemetry=` to locate the exact file. Columns include commanded and actual tip positions, jaw opening, roll, contact count, total contact load, penetration and slip in millimeters, solve time, grip state and reset number. The logger buffers writes for about a second and flushes on disconnect or normal exit.

Include the session CSV, game and physics logs from `Logs`, and steps or screenshots when reporting a problem.

### Read the contact measurements

The display reports total jaw contact load in newtons. The CSV fields `contact_force_n` and `grip_force_n` and the network state field `force_n` refer to this quantity. In the current implicit integration scheme, the solver divides each constraint impulse by the step duration, then sums the magnitudes of those step-average forces across jaw contacts. It excludes tray constraints. This sum loses direction and cannot be interpreted as a net instrument reaction or the normal clamping force on one jaw. Contact values are uncalibrated simulation outputs, unsuitable for estimating measured tool loads or clinical safety limits.

Penetration measures geometric overlap at specified samples. Continuous surfaces can intersect between samples. Slip tracks relative displacement of the grasped material point in the jaw's tangent plane and excludes cumulative path length. See `Source/Physics/README.md` for definitions and numerical safeguards.

The package ships only controlled acceptance records in `Verification`. Personal development sessions, `Saved` caches and runtime logs are excluded. The application creates fresh session directories when it runs.

Only `-LapPhase2Test` counts toward Phase 2 acceptance. It injects events through the UE PlayerController, uses the normal interaction code and checks SOFA's reported contact and grip states. Two older debug options remain available. `-LapAutoDemo` follows a scripted tool path and `-LapKeyTest` assumes the Phase 1 grasp model. Select one automated mode at a time or omit all mode flags for manual use.

## Dependencies, source and rebuilding

- `Source/Physics` contains the physics service source, download and build scripts, dependency versions and checksums, and network tests.
- `Source/LapTrainer` contains the UE project, configuration, assets, C++ and asset generators. Regenerable build caches are omitted.
- `Source/Dependencies/sofa-v26.06.00-source.zip` contains the matching [SOFA source](https://github.com/sofa-framework/sofa/tree/v26.06.00).
- `Licenses` and `Physics` contain third-party licenses and notices.
- Rebuilding requires UE 5.7.4, the Visual Studio C++ toolchain and the dependencies listed in the physics service README. The packaged application runs without those tools.
- `package-manifest.json` records sizes and SHA-256 hashes of distributed files. Logs generated at runtime are outside the manifest.
