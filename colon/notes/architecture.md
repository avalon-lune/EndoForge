[EndoForge](../../README.md) / Architecture

# How a grasp travels through the model

The exterior colon is a useful test of a general problem in soft-tissue simulation. A thin structure can bend sharply at an instrument while the surrounding organ moves as a much larger body. Modeling both motions on one uniform grid would spend much of the computation far from contact.

![The research scene advances the carrier and jaw contacts first, followed by local tissue response, measurement and rendering.](../figures/system.jpg)

## Anatomy and support

Blender and procedural geometry define the surfaces, material directions and attachments. The scene uses **165 generalized coordinates** for large-scale motion, **407,767 material samples** for contact and **2,373,498 surface triangles** for geometric detail. Each representation answers a different question.

The initial pose already includes the effect of gravity. The model estimates posterior support pressure and prestress, then settles under a controlled reload. Closed support pairs can carry compression. Only explicit attachments can continue to transmit tension after adjacent surfaces separate.

[Inspect the anatomy and support calculation](mechanics.md) · [Study support in NumPy](../mechanics/support.py)

## Local deformation

The carrier and jaw contact advance at **480 Hz**. The fold shell takes **60 steps per simulated second**. The coupling averages loads over each local interval. Bending, fiber tension and thickness change are resolved on a 104 × 37 midsurface.

Root reactions press on a local wall patch. The wall update removes the part of those reactions already represented in the carrier motion. The scheme advances in stages without a simultaneous equilibrium iteration across both scales. The rates describe the integration scheme, independent of rendering speed.

![Jaw sections with images and total normal loads.](../figures/contact.jpg)

The fold simulation and the edited film have different clocks. The center frame above is at **28.33 s** in the simulation and **30.40 s** in the film. Each section moves with the instrument. The intersections can therefore pass through different tissue points from one frame to the next.

[Inspect the section coordinates](jaw-sections.json) · [Explore the contact model](../mechanics/README.md)

## Measuring the wall

![Two directions of wall traction. The five-frame median local P90 is 5.754 mm in the first shot and 3.891 mm in the oblique shot.](../figures/directions.jpg)

The analysis fits a rigid transformation to a ring 13–25 mm from a material site on the target tissue. The residual displacement inside 5 mm describes the core of the deformation. **P90** is its 90th percentile, weighted by undeformed triangle area.

The two renderings show frames 319 and 766, each at the center of a five-frame measurement window. These are different maneuvers. Each number characterizes its own loading path. The measure uses correspondence on the mesh, so a camera change alone cannot change the result.

[Run a two-surface example](porting.md) · [Measurement protocol](../validation/README.md) · [Recorded measurements](wall-pulls.csv)

## Light on a moving surface

![Clay and shaded views of one surface study.](../figures/optics.jpg)

The wet-film calculation moves liquid over the surface under pressure, curvature and gravity. The optical path uses the resulting layer to change shading normals and clear-coat response. It leaves the input vertices intact. This makes it possible to compare two material treatments on exactly the same pose.

## What runs where

| Task | Research scene | Independent tools in this repository |
|---|---|---|
| Surface construction | Blender and procedural surfaces | [Paired triangle meshes](../model/section.py) |
| Mechanics | C++ and Eigen, local tetrahedral and shell calculations | [NumPy contact](../mechanics/contact.py) and [shell equilibrium](../model/shell.py) |
| Jaw history | Native contact and replay | [Per-contact friction](../interactions/friction.py) and [replay checks](../interactions/guard.py) |
| Geometric checks | Embree and oneTBB, Warp and CUDA for selected visibility checks | [Material-space analysis](../validation/motion.py) |
| Appearance | Surface transport and shading in the research pipeline | [Film solver](../optics/film.py) and [vertex streams](../unreal/streams.py) |
| Visualization | Unreal Engine 5.7.4, DirectX 12 and DXR path tracing | [Static glTF export](../unreal/gltf.py) |

The examples implement selected mechanisms on small generated specimens. They run on a CPU with Python and NumPy. The optional C++20 program checks the algebra of two contacts. Reproducing the full film would also require the original anatomy, trajectories, native simulator and renderer.

[Run the studies](../README.md) · [Source cross-reference](implementation.md) · [Research archive](archive.md)
