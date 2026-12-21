# EndoForge Phase 9 visual review guide

This candidate is ready for hands-on inspection. The packaged reports identify the automated checks that passed. Visual acceptance remains pending until a reviewer confirms it.

## Start and operate the trainer

Extract the complete archive and double-click `StartTrainer.cmd`. Wait for the physics connection and scene preparation to complete. The packaged application runs without physical instruments, UE, Blender or Python.

1. Press `2` for the left grasp position and `F` to grip. Apply traction with the arrow keys or by right-dragging. Hold `Ctrl` for precision. Each `Ctrl` + wheel detent requests a 0.2 mm vertical move.
2. Press `3` for the right grasp position and `C` to switch tools. Grasp independently with each tool. Hold with one while pulling with the other, then use both together. A frictional grasp allows slip.
3. Use `W` / `S` to move up or down, `T` / `G` to move along the shaft and `Q` / `E` to adjust roll. Press `F` again to release. If the liver blocks the jaws, retract along the approach path before opening. Reset with `R` or `1`.
4. Middle-drag to orbit, use `PageUp` / `PageDown` to change distance and press `Home` to restore the camera. Press `Tab` to change views, `H` for help, `Esc` to release the mouse and request jaw opening, and `F10` to exit.
5. `F5` starts or stops recording, `F6` replays actions and `F7` saves a frozen snapshot. Recording starts from a reproducible reset state. Live instrument input is locked during replay.

## What to inspect

- **Lower edge and distal outline.** Return to the close-up where faceting was previously visible. Orbit left and right. Look for straight segments meeting at sharp angles, isolated triangular protrusions and seams.
- **Grasper contact.** Inspect the site during grip, slight traction and release. Indentations from the rectangular jaws should align with the instrument. Look for unexplained spikes in the wider outline.
- **Deformation.** Check continuity during one- and two-tool movement. Vessel patterns should stay attached to the same tissue points and the tissue should recover on release. Highlights may move with the viewing angle.
- **Liver bed and surrounding tissue.** Inspect the transition between the gallbladder and its attachment, the contours of the fat and the layering between tissues. Watch for plastic-looking color or highlights and overly regular geometry.
- **Control and replay.** Check how promptly the trainer responds to small movements, stops, reversals, release and reset. Record a short exercise and replay it. Confirm that the relationship between tool motion and tissue deformation stays consistent.

When reporting a defect, include the view, instrument, action and a screenshot. A failed visual review calls for further revision even when polygon counts have increased or automated tests pass.

Open `Evidence/visual_gallery.html` for actual UE before-and-after captures and ten neutral-grey views. The grey close-ups retain faint bands of curvature at the distal end for review. Some surface defects may remain.

## Scope

The scene is a synthetic local organ model and shared simulation base. Physics values carry explicit units, directions, state and version identifiers. Real tissue parameters and handle forces have yet to be calibrated. The gallbladder lumen has no fluid pressure model.

The liver is static. Cavity and fat provide context, and ducts and vessels serve as landmarks. The build excludes suturing, complete tissue dissection, general collision detection over entire instruments and the specialized work of Projects 1 and 2. The four supplied frames are for internal coordinate correspondence checks. They do not constitute a research dataset.
