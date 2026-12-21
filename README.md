[![EndoForge — Laparoscopic simulation of the outer colon. A grasper lifts an interloop fold in the V7.0 model at frame 180. Play the 47-second film.](colon/figures/endoforge.jpg)](colon/films/model-film.mp4)

**[Watch the film](colon/films/model-film.mp4)** · **[Quick start](colon/README.md)** · [Model anatomy](colon/notes/mechanics.md) · [Source guide](colon/notes/implementation.md) · [Results](colon/notes/experiments.md) · [Development history](colon/notes/history.md)

# How much of the bowel moves when a grasper lifts a fold?

**EndoForge** is a soft-tissue simulation platform for studying laparoscopic manipulation of the outer colon. It models the bowel wall, supporting loops and the thin fold held between the jaws. Researchers can follow the same material points through compression, sliding, traction and release.

In a matched pull, the grasped region moved almost the same distance in two model versions. The tissue underneath moved **28.1% less** in the newer model. That distinction is central to the design. A strong local pull need not move the whole scene with it.

## How the bowel is supported

![Three gray anatomical studies showing the isolated colon, neighboring bowel loops and the posterior support bed.](colon/figures/anatomy.jpg)

The scene starts with the bowel supported in a supine reference pose. The solver estimates the pressure and internal stress needed to hold that pose under gravity. Neighboring surfaces can bear weight, slide and separate. A compliant bed represents deeper support beyond the visible anatomy.

The V7.0 model contains **37 tissue components** and **2.37 million surface triangles**. A reduced model with 165 generalized coordinates carries large-scale motion. Local tetrahedral and shell calculations resolve the details around the jaws.

### A thin fold with a free edge

![Two faces of the synthetic interloop fold and its measured model thickness, from 0.06 to 1.35 mm.](colon/figures/fold.jpg)

The two faces share a midsurface. Their normal separation sets local thickness. The attached root transmits load into the host wall, while the free edge bends and twists. Two families of fibers resist stretching only when taut.

[Explore the fold, attachments and gravity model →](colon/notes/mechanics.md)

## Inside a grasp

![Instrument-following sections through the grasp, traction and release of a fold. Orange marks the fold. The scale bar is 2 mm.](colon/figures/contact.jpg)

The section follows the grasper during the V7.2 fold study. Times refer to the original simulation, before editing. At 28.33 seconds, the two jaws carry **0.220 N** and **0.386 N** of normal load. By 33.40 seconds both are unloaded. Each value includes contact anywhere on that jaw, including areas outside the section.

The instrument and bulk tissue advance at **480 Hz**. A **60 Hz** shell model resolves bending, compression and relaxation. It transfers local reactions to the host wall after removing the net force and moment already carried by the bulk motion.

[Inspect all four sections and the contact equations →](colon/notes/mechanics.md)

## How the tissue recovers

![Center indentation after the grasper unloads. The V5.1 depression deepens at frame 95, while the V6.0 and V7.0 depressions become shallower.](colon/figures/indentation.png)

**Jaw force and tissue recovery have different time scales.** A Maxwell attachment model controls delayed load transfer. Two Kelvin branches track faster and slower recovery in the wall. Local thickness changes how deeply the surface indents under pressure.

At frame 94 the jaw load reaches zero. In the next frame the depression deepens by 0.790 mm in V5.1, but becomes 0.163 mm shallower in V6.0 and 0.254 mm shallower in V7.0.

[![Synchronized V5.1 and V7.0 motion. The lower tissue moves less while the grasped region travels a similar distance. Open the full comparison.](colon/figures/matched.webp)](colon/films/matched-traction.mp4)

**[Play the synchronized comparison](colon/films/matched-traction.mp4)** · [Still at frame 172](colon/figures/transfer.jpg) · [Read the measurements](colon/notes/experiments.md)

| Matched motion study | V5.1 | V6.0 | V7.0 |
|---|---:|---:|---:|
| Grasped fold region, mean RMS displacement | 15.99 mm | 15.92 mm | 15.82 mm |
| Lower tissue, mean RMS displacement | 11.75 mm | 10.89 mm | **8.45 mm** |
| Whole fold, time to 10% residual shape change | 0.80 s | 0.93 s | **1.07 s** |

The first two rows average frames 172–180 against frame 154. For recovery, we remove translation and rotation and count from frame 184 to the first frame where the remaining RMS shape change falls to 10% or less of its frame 184 value.

## Two directions of traction

![Two pulls on the colon wall. Local displacement increases by 44.56 percent and 45.96 percent under the revised paths.](colon/figures/traction.jpg)

A separate wall experiment tests how the model handles larger movements. V7.2.1 changes grasper travel and orientation while keeping the material law, camera and timing fixed. The local 90th-percentile displacement rises by **44.56%** and **45.96%**. The connected area above the deformation threshold grows by **91.22%** and **45.92%**. Percentages use unrounded medians over five frames.

[Compare both trajectories and inspect threshold sensitivity →](colon/notes/experiments.md)

## Light on a moving surface

![A matched clay and shaded view with color, normal and film maps from the surface material.](colon/figures/optics.jpg)

A thin surface film follows the moving tissue. Changes in local area, curvature and pressure redistribute the film and alter reflections. The shading model leaves surface positions unchanged, so the silhouette can be checked independently in the clay view.

## Run a numerical experiment

From the repository root, use Python 3.10 or newer in a virtual environment. The first two experiments use a generated specimen and run on the CPU.

```sh
python -m pip install -r colon/requirements.txt
python -m colon.examples.indentation
python -m colon.examples.fold --output fold.gltf
python -m colon.validation.evidence
```

In the [indentation experiment](colon/examples/indentation.py), the probe holds its position while the reaction falls from **0.0812 N to 0.0645 N**. At 0.75 s the load is zero, yet a depression remains. In the [fold experiment](colon/examples/fold.py), inspect the two surfaces of a lifted shell in a glTF viewer. The last command recomputes the headline comparisons from the published measurements.

[Installation and tests](colon/README.md) · [Independent C++20 check](colon/native/README.md) · [Measure a new surface](colon/validation/README.md)

## Inside the implementation

The full scene uses the tools below. This repository provides independent numerical studies of selected mechanisms and an export interface. The films show the complete research scene.

| Component | Implementation | Research use |
|---|---|---|
| Geometry | Blender and procedural surface construction | Inspect attachments and thickness variation |
| Mechanics | C++ and Eigen, Python and NumPy | Trace contact loads and local deformation |
| Visibility | NVIDIA Warp and CUDA | Inspect exposure and occlusion from multiple views |
| Rendering | Unreal Engine 5.7.4 and DXR path tracing | Evaluate folds, silhouettes and moving highlights |
| Verification | Embree and independent numerical tests | Check intersections and sensitivity to time step and mesh size |

[Follow the source from jaw motion to surface response](colon/notes/implementation.md) · [Compare six model revisions](colon/notes/history.md)

**Reuse.** The newly written numerical source files marked with an Apache-2.0 identifier are available under the [Apache License 2.0](colon/Apache-2.0.txt). Text, figures, measurements, films and pre-existing components retain their respective rights.

[Rights and dependencies](colon/THIRD_PARTY.md) · [Contribute](colon/CONTRIBUTING.md) · [Cite EndoForge](CITATION.cff)

**Research scope.** The anatomy is synthetic. The fold is modeled as a peritoneum-like reflection between bowel loops. The reported measurements characterize particular simulations. They do not establish patient-specific anatomy, clinical force accuracy or suitability for surgical guidance.

---

Maintained by [Avalon](https://github.com/avalon-lune) · [Issues](https://github.com/avalon-lune/EndoForge/issues) · [Earlier work · Gallbladder simulation](https://github.com/avalon-lune/EndoForge/blob/e2108f0bc7f4aa88df417770428cc62bf32026d4/README.md)
