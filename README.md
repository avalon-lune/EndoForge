[![EndoForge — Two studies of surgical soft tissue. A laparoscopic grasper lifts tissue between bowel loops. An endoscopic grasper pulls a mucosal fold. Explore the films and interactive measurements.](docs/studies/endoforge.jpg)](https://avalon-lune.github.io/EndoForge/)

**[Outside the colon](colon/overview.md)**　 ·　 **[Inside the colon](endoluminal/README.md)**　 ·　 [Track a point](https://avalon-lune.github.io/EndoForge/#track)　 ·　 [Run the experiments](#run-the-experiments)　 ·　 [Downloads](https://github.com/avalon-lune/EndoForge/releases/tag/research-2026.12)

# EndoForge · Surgical soft-tissue simulation

How does a local grasp move the tissue around it? EndoForge connects instrument contact, tissue mechanics and image formation. Two studies follow the response to a pull, one from outside the bowel and one from within its lumen.

## 01　How far does a pull travel?

[![A laparoscopic grasper lifts and releases a thin fold between bowel loops in a continuous six-second simulation.](colon/figures/motion.webp)](https://avalon-lune.github.io/EndoForge/#outside)

The fold bends sharply between the jaws while the wall underneath moves with it. Tracking the same material points over time separates the local deformation from the movement of the supporting bowel. After release, the two surfaces can slide independently.

[Watch the 47-second film](https://avalon-lune.github.io/EndoForge/#outside) · [Explore the exterior model](colon/overview.md) · [Use your own mesh](colon/notes/porting.md)

## 02　What does a pixel follow?

[![A green circle follows a material point. A gold square stays at one pixel. At frame 52 the pixel starts seeing a jaw. The two axial depths diverge.](endoluminal/figures/track.jpg)](https://avalon-lune.github.io/EndoForge/#track)

Inside the transverse colon, the grasper pulls a fold towards the camera. A point on the mucosa moves **1.342 mm** closer along the optical axis. The pixel that contained it at frame 23 starts seeing the grasper at frame 52. At that frame the pixel sees jaw 203 at **19.577 mm**. The point itself remains visible elsewhere at **19.455 mm**.

[Play the stereo film](https://avalon-lune.github.io/EndoForge/#inside) · [Step through the 96 frames](https://avalon-lune.github.io/EndoForge/#track) · [Compare both eyes](https://avalon-lune.github.io/EndoForge/#stereo) · [Explore the wall model](endoluminal/README.md)

## From contact to measurement

The studies share a source colon geometry. Each has its own instrument, target, dynamics and camera. The films show separate maneuvers.

| | [Exterior colon](colon/notes/architecture.md) | [Endoluminal colon](endoluminal/notes/protocol.md) |
|---|---|---|
| Load path | Supported bowel and a thin attached fold | A continuous wall and a mucosal fold |
| Mechanics | 480 Hz bulk contact and a 60 Hz local shell | 480 Hz reduced finite elements, frictional contact and viscoelastic response |
| Imaging | Unreal Engine and DXR | Mitsuba 3, Dr.Jit and a calibrated stereo pair |
| Measurements | Indentation, spread, slip and recovery | Jaw loads, 3D motion, visibility and axial depth |

## Run the experiments

Start at the repository root with Python 3.10 or later, or unpack the [small numerical release](https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-numerical-experiments.zip). The first experiment uses only the standard library.

```sh
python -m endoluminal.verify
python -m endoluminal.measurement
```

To reproduce the mechanics examples, install NumPy in a virtual environment and run the following commands on a CPU.

```sh
python -m pip install -r colon/requirements.txt -r endoluminal/requirements.txt
python -m colon.examples.indentation
python -m endoluminal.examples.replay_contact
python -m endoluminal.examples.compression
```

| Experiment | A result to check |
|---|---|
| [Hold a probe at 1 mm](colon/notes/lab.md) | The reaction falls from 81.23 to 64.51 mN before unloading. |
| [Change the attachment of a fold](colon/model/README.md) | Solve a tapered sheet and inspect the exported glTF mesh. |
| [Reconstruct contact from pad geometry](endoluminal/notes/contact.md) | At frame 23, 149 and 303 loaded sites yield nearly equal total loads. |
| [Change the compression rate](endoluminal/notes/compression.md) | At 60% compression, the tenth loading ramp reaches 37.62 or 228.56 kPa. |
| [Trace a sightline through a mesh](endoluminal/reader/README.md) | A jaw can hide a point from one camera while the other still sees it. |

## Research use

The open numerical software reproduces selected experiments and measurements. Producing the films also requires the full simulation scenes, native solvers and rendering assets. The anatomy and motions are synthetic. The results do not establish clinical accuracy or patient-specific tissue properties.

Cite [EndoForge](CITATION.cff), the study you used and its release or commit. Marked numerical source files use Apache-2.0. Inputs, figures, films and earlier components have [separate terms](RIGHTS.md).

[Releases](https://github.com/avalon-lune/EndoForge/releases) · [Contributing](CONTRIBUTING.md) · [Research archive](docs/README.md) · [Issues](https://github.com/avalon-lune/EndoForge/issues) · [Avalon](https://github.com/avalon-lune)
