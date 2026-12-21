# EndoForge Phase 8 test guide

This build tests the shared simulation before Projects 1 and 2 branch. The packaged verification reports identify the exact files, checks that passed and measured values. Clinical validity and instructor approval require separate review.

## Start the application

Extract the entire archive and double-click `StartTrainer.cmd`. The package includes the physics service and runs without UE, Blender, Python or physical instruments. Wait for the indicators on the right to show that physics is connected and the scene is ready. Use a GPU supporting DirectX 12, Shader Model 6 and hardware ray tracing. Performance figures apply to the machine listed in the report.

For editing in UE, use `Source/Prototype/LapTrainer/LapTrainer.uproject`. Follow `Source/Scripts/README-Phase8.md` to start the physics service first, then open the editor through the development launcher. Opening the project file directly skips Phase 8 selection and physics startup.

## Run a complete exercise

1. Press `2` and wait for the left tool to reach the preset grasp position. Press `F` to close the jaws. Use the arrow keys or right-drag and watch the gallbladder deform under frictional contact. Hold `Ctrl` for fine control.
2. Use `Ctrl` + wheel for 0.2 mm vertical increments. `W` / `S` move up and down, `T` / `G` move along the shaft and `Q` / `E` adjust roll. Keep movements small and slow while refining the grasp.
3. Press `3` for the right preset. Switch tools with `C` and toggle each grasper independently with `F`. Hold with one and pull with the other, then try holding with both. The tissue may slip when friction is insufficient.
4. Press `F` again to release. If the static liver obstructs opening, retract along the approach path and try again. Press `R` or `1` to reset. Middle-drag to orbit, use `PageUp` / `PageDown` to change distance and press `Home` to restore the camera.
5. Press `F5` to begin recording from a reproducible reset state and press it again to stop. `F6` replays the actions while locking live instrument input. `F7` saves a frozen snapshot.
6. Press `H` for help, `Tab` to switch views, `Esc` to release the mouse and request jaw opening, and `F10` to exit.

## What to inspect

- Check the gallbladder outline for smoothness up close and at oblique angles. Confirm that the tissue and tool surfaces remain easy to distinguish.
- Watch whether vessels, color and surface detail move with the tissue. Specular highlights can shift with the camera and are unsuitable as fixed tissue labels. Geometric normal data excludes material normal maps.
- Test starts, stops, reversals and tool switching in fine, normal and fast modes. Check that the physics state stays healthy during traction, release, replay and reset. If a protective stop occurs, reset and retain the logs.
- The cavity and fat form the workspace background and lack general contact response. Free passage outside the workspace gives no evidence of full-tool or whole-tissue collision handling.

## Scope

Phase 8 improves the shared display geometry, materials and rendering while retaining the verified physics and recording systems. Four internal paired checks test correspondence among RGB, camera, state and geometry. The two research datasets remain separate work. Phase 8 did not start Project 1's highlight decomposition, curvature and tracking or Project 2's colonoscopy scene and cross-frame correspondence.

The organ is idealized and synthetic. The liver is static, and ducts and vessels serve as landmarks. Full dissection, suturing, calibrated tissue parameters and handle force feedback are outside scope. Real surgical image fidelity and medical validity remain unverified. The packaged licenses identify third-party frameworks and authors.
