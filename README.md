[![EndoForge — Laparoscopic simulation of soft tissue. A grasper lifts a thin fold between bowel loops. Open the 47-second research film.](colon/figures/endoforge.jpg)](colon/films/README.md)

**[Watch the film](colon/films/README.md)** · **[Run the experiments](colon/README.md)** · [Explore the architecture](colon/notes/architecture.md) · [Bring your own mesh](colon/notes/porting.md)

# EndoForge · Laparoscopic soft-tissue simulation

EndoForge is a medical simulation platform for research on soft tissue. It connects instrument contact, tissue mechanics and surface rendering. Its **exterior colon model** shows how a grasper presses the bowel wall, lifts a fold between loops and releases it.

A moving bowel loop can make a local indentation hard to see. By tracking the same tissue points over time, researchers can account for motion of the surrounding wall, measure how far deformation spreads from the jaws and follow recovery after release.

**The film** shows the full research scene. **The public code** provides independent CPU experiments, mesh analysis tools and a glTF exporter. The anatomical assets and native simulator used for the film are separate.

## How the platform works

![Supported anatomy and instrument motion drive bulk contact. The fold and wall respond locally. Surface geometry and loads feed motion analysis and rendering.](colon/figures/system.jpg)

The instrument and the bulk tissue advance at **480 Hz** in simulation time. A **60 Hz** shell resolves bending in the fold. At its root, the solver passes local reactions to the wall after removing the force and moment already carried by the bulk model.

The full scene uses C++ and Eigen for mechanics and Unreal Engine with DXR for rendering. At each step, researchers can measure deformation directly on the mesh and study how fluid redistribution changes reflections on that same geometry.

[Architecture and technology stack](colon/notes/architecture.md) · [Equations and source files](colon/notes/implementation.md)

## The exterior colon model

![Isolated colon, adjacent bowel loops and posterior support bed. The scene contains 37 tissue components and 2,373,498 surface triangles.](colon/figures/anatomy.jpg)

The bowel starts in a supported supine pose. **1,422 pairs of support samples** can carry compression and unload as surfaces separate. An attached fold has its own load path. Its two faces determine local thickness, and fibers resist stretch as they become taut.

[![A six-second continuous shot of the grasper entering, lifting the fold and withdrawing.](colon/figures/motion.webp)](colon/films/README.md)

*Follow the free edge as the jaws open. The tissue below can slide independently.* [Watch all four shots at original speed](colon/films/README.md)

### Contact beneath the jaws

![Three tool-fixed sections show grasp, traction and release. The fold is violet. The bar represents 2 mm.](colon/figures/contact.jpg)

At **28.33 s** the fold bends between the jaws. By **33.40 s** both jaws are unloaded. The clock follows the simulation. Each force sums contact over an entire jaw, including contact outside the section.

[Inspect the fold, thickness map and contact sections](colon/notes/mechanics.md)

### From geometry to appearance

![One instant in clay, tissue labels and the final rendered view.](colon/figures/layers.jpg)

The wet surface model redistributes fluid as the tissue changes shape. It adjusts the shading normals without moving the vertices. The geometry view lets a researcher inspect the crease under the instrument independently of its highlights.

[Surface film](colon/optics/README.md) · [Rendering interface](colon/unreal/README.md)

## Run two experiments on a CPU

The examples use Python 3.10 or newer and NumPy. Run these commands in a virtual environment at the repository root. [Installation and tests](colon/README.md)

```sh
python -m pip install -r colon/requirements.txt
python -m colon.examples.indentation --csv probe.csv
python -m colon.examples.fold --output fold.gltf
```

### Does the tissue recover as soon as the probe lifts?

![Probe reaction at three relative thicknesses. At reference thickness the force drops from 81.23 to 64.51 mN at 1 mm of prescribed probe travel.](colon/figures/probe.jpg)

With probe travel held at **1 mm**, the reaction force falls from 81.23 to 64.51 mN. At **0.75 s** the load is zero and a **0.085 mm** depression remains. [Repeat the thickness sweep](colon/notes/lab.md)

### How does an attachment constrain a fold?

![Computed equilibrium of a generated sheet with a fixed root and three lifted vertices. The wireframe underneath is the rest shape.](colon/figures/specimen.jpg)

The second experiment solves a static equilibrium on a tapered sheet. Open `fold.gltf` to inspect both faces, then change the attachment or fiber directions in the [shell model](colon/model/README.md).

## Reuse the methods

| Research question | Supply | Read out |
|---|---|---|
| [Where did a surface deform?](colon/notes/porting.md) | Corresponding meshes and a material site | Local displacement and connected area |
| [How does a fold carry load?](colon/model/README.md) | Paired surfaces and prescribed constraints | Equilibrium shape and attachment reactions |
| [How much does tissue slip at a jaw?](colon/interactions/README.md) | Contact IDs, normals, loads and relative motion | Tangential force and slip per contact |
| [How does moisture affect reflection?](colon/optics/README.md) | Moving triangles and nodal loads | Film thickness and wet normals |

In a [worked example with two independent sheets](colon/notes/porting.md), sliding one sheet **8 mm** leaves the measured deformation of the stationary sheet at zero. Lift the target sheet by **3 mm** and the method detects a **126.08 mm²** patch, whether or not the neighbor slides. You can apply the analysis to corresponding mesh states from another solver.

[Measurement protocol](colon/validation/README.md) · [Independent C++20 contact check](colon/native/README.md) · [Contribute](colon/CONTRIBUTING.md)

---

**Research scope.** The anatomy is synthetic. The fold represents a peritoneum-like structure between bowel loops. The measurements describe these simulations and do not establish clinical force accuracy or patient-specific behavior.

**Rights.** The independently written numerical source files marked `Apache-2.0` use the [Apache License 2.0](colon/Apache-2.0.txt). Text, illustrations, films, measurements and pre-existing components retain their respective rights.

[Cite EndoForge](CITATION.cff) · [Rights and dependencies](colon/THIRD_PARTY.md) · [Research archive](colon/notes/archive.md) · [Issues](https://github.com/avalon-lune/EndoForge/issues) · [Avalon](https://github.com/avalon-lune)
