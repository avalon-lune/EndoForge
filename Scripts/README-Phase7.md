# EndoForge Phase 7 — shared anatomy, materials and laparoscopic rendering

Avalon created and maintains this project.

## Start and control the trainer

Extract the entire archive and run `StartTrainer.cmd`. The launcher starts the bundled native physics service, then opens the Phase 7 UE scene. The package runs without the UE editor, Blender or Python. The graphics card and driver must support DirectX 12, Shader Model 6 and hardware ray tracing. Consult the test reports for measured performance.

Wait for scene preparation to finish. Press `2` to approach the left grasp point and `F` to close the jaws. Press `3` for the right grasp point and `C` to switch tools.

| Action | Control |
|---|---|
| Move the tool | Arrow keys or right-drag |
| Raise or lower | `W` / `S` or the wheel |
| Move precisely | Hold `Ctrl`. Each `Ctrl` + wheel detent requests 0.2 mm of travel. |
| Latch or release the jaws | `F` |
| Close temporarily | Hold `Space` |
| Insert or retract along the shaft | `T` / `G` |
| Roll the instrument | `Q` / `E` |
| Orbit, adjust viewing distance or restore the camera | Middle-drag, `PageUp` / `PageDown` or `Home` |
| Reset | `R` or `1` |
| Record, replay or save a frozen snapshot | `F5`, `F6` or `F7` |
| Exit | `F10` |

Stop recording before closing the application. If the collision guard prevents the jaws from opening, retract the instrument and try to release again.

## Replay compatibility

This version records new collision search and parallel execution settings. Use the matching earlier package for older recordings and create new recordings for Phase 7. Strict replay validation can reject recordings when effective thread configurations differ between machines. The application reports the mismatch and rejects the incompatible configuration.

## Scene and verification

Phase 7 retains the Phase 6 native solver, corrects the liver's physical and display surfaces and reruns physics verification on the new geometry. It also improves the original models, surface materials, endoscopic lighting and appearance records. Extra rendering detail leaves physics resolution unchanged.

The pale layer between the gallbladder and liver bed visualizes native attachment constraints. It has no independent membrane finite element model. Ducts and vessels serve as orientation landmarks. The scene remains synthetic and has yet to reproduce the appearance of real surgical footage. The liver and local abdominal structures are mostly static. Gallbladder dissection, suturing and clinically calibrated force feedback are outside scope. Shadows and highlights come from the renderer. Exported geometric normals exclude fine detail from material normal maps.

Source code lives under `Source/` and models under `Assets/Phase7/`. Check `Verification/verification-index.json` in the package and the final acceptance file beside the ZIP for results. The instructor's original reference images are excluded from the application textures and public assets.
