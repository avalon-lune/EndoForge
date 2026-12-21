# EndoForge Phase 3 — two instruments and physical cutting

Use a keyboard and mouse to grasp, pull, cut and release a thin sheet of tissue with a grasper and scissors. The UE project and executable retain the internal name `LapTrainer`. This engineering prototype uses material and contact parameters that have yet to be calibrated against real tissue. See `Source/docs/PHASE3.md` for the scope and the discrete cutting method.

## Start and exit

1. Extract the full archive to a writable local directory. Keep every folder under `EndoForge`.
2. Double-click `StartTrainer.cmd` and wait for the local physics service and UE window.
3. For ordinary testing, you can run the package without the UE editor, Blender, Python, the full SOFA SDK or physical instruments.
4. Press `F10` or close the window. The launcher then stops only the physics service it created.

This build targets 64-bit Windows and DirectX 11. If the Visual C++ runtime is missing, run `Engine/Extras/Redist/en-us/vc_redist.x64.exe`. Phase 3 has its own endpoint, `127.0.0.1:47323`, separate from Phases 1 and 2. Run one Phase 3 instance at a time. If another application has the port, the launcher reports the conflict and leaves that application alone. Use `StartTrainer.cmd` so the physics service starts with the game.

## Control both instruments

You control one instrument at a time. Press `C` to switch. The inactive tool stays where it last arrived. With the grasper selected, `F` toggles a latch that keeps the jaws closed while you operate the scissors. With the scissors selected, `F` can release the grasper. To close it again, switch back to the grasper first. The status bar shows the active tool, grip and cutting state.

| Action | Control |
|---|---|
| Switch between grasper and scissors | `C` |
| Close or open the active tool | Hold or release `Space`. A latched grasper stays closed after you release the key. |
| Toggle the grasper latch | `F` with the grasper selected. With scissors selected, `F` can only release the grasper. |
| Move the active tip horizontally | Right-drag or use the arrow keys. Directions follow the camera. |
| Raise or lower the tip | `W` / `S` or the wheel |
| Insert or retract along the shaft | `T` / `G` |
| Roll about the shaft | `Q` / `E` |
| Move precisely or quickly | Hold `Ctrl` or `Shift` while moving |
| Select the initial or two-tool preset | `1` / `2`. Both reset the tissue. |
| Move the scissors to the ready position | `3` keeps the current tissue and cuts intact |
| Reset tissue and instruments | `R` |
| Cycle through four views | `Tab` |
| Toggle help | `H` |
| Release the tools and mouse | `Esc`, then right-click to recapture |
| Exit | `F10` or close the window |

### Make a first cut

1. Press `2` to reset the sheet and send both tools to their ready positions. Wait for them to arrive. Use `Tab` to get a clear view of the free edge.
2. Select the grasper, guide the free edge between the jaws and press `F` to latch them. Once the display confirms a grip, use `Ctrl+W` to lift the sheet slightly.
3. Press `C` to switch to the scissors. The grasper stays in place with the jaws closed. Press `3` if you need to position the scissors without resetting the sheet.
4. Approach the sheet with the blades open using the arrow keys and `W` / `S`. Hold `Space` until the blades close far enough to register a cut. A tap may end before the trigger angle. Release `Space` and wait for the blades to reopen fully. Lift clear, move to the next location, lower the blades and close again. Repeat to extend the incision. Dragging closed blades sideways cannot start another cut.
5. Switch back to the grasper and apply gentle traction. Inspect the opening and the connections that remain. Press `F` to unlatch the grasper and release the tissue.
6. Press `R` to restore the intact sheet, clear the cuts and reset both tools to open.

A cut requires tissue contact and blade closure. Moving open scissors across tissue or closing them in the air should leave the cut count unchanged. Mesh resolution limits incision accuracy. If a guard triggers, release the controls, press `R` and keep the logs. When the solver reports an unhealthy state, the model freezes at the last accepted pose, including the jaw animation.

## Physics and visualization

Each cut alters the load-bearing connections. Both the remaining sheet and separated pieces continue to move under the physics solver. UE receives tissue positions, cut state and actual instrument poses in the same message. This phase focuses on thin practice sheets. General cutting of solid organs, suturing, knot tying, electrocautery, bleeding, hardware force feedback and clinical validation remain outside its scope.

### How the mesh splits

The 120 × 80 × 1.5 mm sheet weighs 14.4 g. Extruding a 425-point midsurface with 5 mm spacing produces an initial mesh of 850 nodes, 2,304 tetrahedra and 1,696 exterior triangles. Both layers of the back row are fixed.

A cut follows selected mesh edges through the full thickness. It splits the corresponding material nodes, retains the tetrahedra, mass and pre-cut motion, and creates exposed sidewalls. Node and exterior triangle counts increase.

The solver collects candidate edges only while the inner blades touch tissue during the current closure. Each edge midpoint must lie within 3.6 mm of an actual contact point and inside the bounded length and width of the closing blades. At the trigger angle, the solver selects a nonbranching path along eligible edges. Each closure can commit at most one batch of cuts. Reopen the blades fully before cutting again.

The 5 mm grid limits how closely the incision follows the blade. The display counts successful cut batches and reports the sum of the original lengths of severed mesh edges. Neither measure tracks mouse travel.

### Solve, contact and safeguards

SOFA uses `TetrahedronFEMForceField` in large-deformation mode with frictional contact. Young's modulus is 25 kPa, Poisson's ratio is 0.35 and density is 1,000 kg/m³. One accepted update advances simulation time by 1/30 second. When a candidate fails numerical checks, the solver restores the preceding state and retries with two and then four smaller substeps. Rendering runs independently. Solve time determines the achieved update rate, so the fixed interval gives no guarantee of sustained 30 Hz operation.

The contact solve uses numerical regularization with uncalibrated parameters. UE displays the outer surface of the volume mesh, including the new incision sidewalls. With gravity disabled, separated pieces can continue moving under elasticity and contact alone.

The jaws and sheet use point and triangle collision models. Tissue self-contact, full-shaft collisions, instrument-to-instrument collisions and continuous segment collision detection are absent. The value in newtons on the display is model contact load from the last successful substep. It cannot establish a measured tool force, a net reaction, an average over the entire update or a tissue injury threshold.

A failed physics scene rebuild retains the previous complete state. Ordinary solves check numerical values, element quality and contact load. If all substep options fail, the solver rolls back, clears grip and closure commands and counts a guard event. Numerical or element quality failures also freeze the model until `R`. Standard automated acceptance requires zero guard events. Adaptive retries have their own counter. Timing results apply to the tested computer and workload. Slow physics steps increase input latency and hard real-time operation remains unverified.

Instrument detail, surface materials and the cut display aid inspection. They leave physics resolution unchanged and provide no evidence of real tissue properties. The Phase 2 thick-pad delivery remains in its original directory, separate from this package.

## Verification and feedback

`Verification/` contains native physics tests, actual TCP exchanges, UE input tests, captures, session CSVs, build logs and executable hashes. Consult the original JSON reports for criteria and measured values.

The capture sequence runs from `phase3_01_ready.png` through `phase3_07_reset.png`. These two frames come from the standalone input test.

![Grasper applying traction to the sheet](Verification/phase3_03_traction.png)

![Tissue separation after a cut](Verification/phase3_05_separation.png)

Use the images for visual inspection. To check changes in connectivity, mass conservation and restoration of the intact mesh after reset, read `Verification/phase3-physics-test-results.json` and `Verification/phase3-input-test.json`. See `Verification/verification-record.md` for measured solve times and an index of the evidence.

Repeat the UE input check in PowerShell.

```powershell
& .\StartTrainer.ps1 -LapPhase3Test -LapAutoExit -LapCaptureDir 'C:\Temp\EndoForgePhase3'
```

The test injects software events through the UE PlayerController and checks the resulting physics state. Hardware input feel and clinician acceptance require hands-on review. `-LapAutoDemo`, `-LapKeyTest` and `-LapPhase2Test` do not count toward Phase 3 acceptance.

New runtime logs go to `Logs/` and session CSVs go to the game's `Saved/Sessions/` folder. Search for `LAP_SESSION telemetry=` in the game log to find the exact path. When reporting an issue, include the camera view, tool, keys and preset, along with logs, the session CSV and a screenshot.

## Source, dependencies and integrity

- `Source/Physics/` contains physics source, build and test scripts, dependency versions and hashes.
- `Source/LapTrainer/` contains the UE project, assets, configuration and source.
- `Source/Scripts/` contains assembly, testing and archive verification scripts.
- `Source/docs/PHASE3.md` explains the implementation and limitations.
- `Source/Dependencies/sofa-v26.06.00-source.zip` contains the matching SOFA source.
- `Licenses/` and `Physics/licenses/` contain third-party licenses and notices.
- `package-manifest.json` lists distributed file sizes and SHA-256 hashes. It excludes logs and sessions created later.

To rebuild, restore the repository layout under `Physics/`, `Prototype/LapTrainer/`, `Scripts/` and `docs/`. Install UE 5.7.4 and the corresponding C++ toolchain. Keep downloaded SDKs in the repository's `ThirdParty/` directory. See the [public EndoForge repository](https://github.com/avalon-lune/EndoForge). A local delivery alone does not indicate that a GitHub Release has been published.
