[![Inside the fold. A synthetic endoscope records a single grasper pulling a mucosal fold.](figures/inside.jpg)](https://avalon-lune.github.io/EndoForge/#inside)

[EndoForge](../README.md)　 ·　 **[Play the stereo film](https://avalon-lune.github.io/EndoForge/#inside)**　 ·　 [Track the fold](https://avalon-lune.github.io/EndoForge/#track)　 ·　 [Download the original MP4](https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-endoluminal-stereo.mp4)　 ·　 [Methods](notes/protocol.md)

# What does a pixel follow?

A grasper pulls a mucosal fold in a synthetic transverse colon. The camera
stays still. One tissue point moves towards it by **1.342 mm** along the
optical axis. The left pixel that contained the point at frame 23 starts
seeing the grasper at frame 52.

You can check the change in depth, replay individual contacts and solve a
layered compression experiment on a CPU. The measurements come from a
96-frame stereo sequence. The compression test uses an independent specimen.

[![The axial depth of mucosal point 78778 diverges from the first surface seen through the original pixel.](figures/track.jpg)](https://avalon-lune.github.io/EndoForge/#track)

At frame 52 the left ray hits jaw 203 at **19.577 mm**. Point 78778 is
visible at **19.455 mm** at a different location in the image.

## One wall, from mucosa to outer surface

![The selected segment in the transverse colon and a cutaway of the volume mesh at the fold.](figures/wall.jpg)

The full circumference of a **107.49 mm** segment is represented by 119,304
nodes and 632,448 tetrahedra. Each of 13,256 material columns connects the
inner and outer surfaces through eight numerical intervals. The grasper
loads a continuous part of the wall near the crest of a semilunar fold.

Gravity, luminal pressure and support contribute to the initial balance.
The solver advances 553 reduced tissue coordinates and a spring-loaded grasper
at 480 Hz. The two frictional pads allow slip. A fixed stereo pair records
one exposure every 16 steps.

## What the camera sees

![Frame 72 in the left eye. Color, axial depth, object identity and tissue motion relative to frame 23.](figures/measurements.jpg)

The four views share one exposure. Light colors in the depth map indicate
nearer surfaces. In the identity map, teal marks tissue (110), blue the
sheath (201), light grey the clevis (202), orange jaw 203 and coral jaw 204.
In the displacement map, the grey instrument has no tissue
value. The colored bins describe the magnitude of **3D** motion from frame 23.

The midpoint between the jaw tips moves **1.830 mm** from frame 23 to 95.
The initially loaded tissue lifts **1.494 mm** relative to its surroundings.
Lift is the median over the final eight frames of the area-weighted median
across 452 initially loaded sites, including hidden sites. The [measurement
protocol](notes/protocol.md) gives the reference ring, sampling rules and limits.

## One sightline can be blocked

[![At frame 41 jaw 203 hides material point 84100 in the left eye. The right camera sees the tissue.](figures/stereo.jpg)](https://avalon-lune.github.io/EndoForge/#stereo)

The left camera gains sight of point 84100 at frame 42. The right camera
sees it throughout. Even when a point is visible, the neighboring pixel
centers used for interpolation can fall on different triangles. The choice
of visibility test changes which points enter a stereo evaluation.

[Inspect both eyes](https://avalon-lune.github.io/EndoForge/#stereo) · [Download two geometry frames](https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-stereo-geometry.zip)

## Start with the measurements

Use Python 3.10 or later at the repository root. The first two commands use
only the standard library.

```sh
python -m endoluminal.verify
python -m endoluminal.measurement
```

| Observation | How to check it |
|---|---|
| A fixed pixel changes surfaces | [Follow the left pixel and point 78778](measurement/README.md) through frame 52. |
| Occlusion differs between eyes | Run the measurement command with `--frame 41` and `--frame 42` to compare point 84100. |
| A wall can hide itself | [Reconstruct a point from its triangle](reader/README.md). The optional two-frame extract also shows how two different faces of the same wall intersect one ray. |

## Run the mechanics examples

In a virtual environment, install NumPy and run the following commands from
the repository root.

```sh
python -m pip install -r endoluminal/requirements.txt
python -m endoluminal.examples.replay_contact
python -m endoluminal.examples.compression
python -m unittest discover -s endoluminal/tests -v
```

### What does each jaw carry?

Both jaws press on the fold. Their integrated loads can be close even when
the two contact patches differ considerably in area and number of samples.
The example evaluates 860 site observations across two frames. They come
from 636 distinct material points.

| Frame | Jaw 203 | Jaw 204 | Loaded sites |
|---:|---:|---:|---:|
| 23 | 33.678 mN | 33.680 mN | 149 + 303 |
| 95 | 36.092 mN | 35.645 mN | 132 + 276 |

[Reconstruct the contact loads](notes/contact.md) · [Read the contact law](mechanics/contact.py)

### What does loading speed change?

![Tenth loading branch at two compression rates. At 60 percent, the fast ramp reaches 228.56 kPa and the slow ramp 37.62 kPa.](figures/compression.jpg)

Compress the layered specimen to 40% of its initial thickness. At the end of
the tenth loading ramp, the engineering stress reaches **37.62 kPa** at
0.01 s⁻¹ and **228.56 kPa** at 1 s⁻¹. The solver advances the internal state
through conditioning and checks 241 points on each reported loading curve.

[Inspect the compression experiment](notes/compression.md) · [Read the solver](mechanics/coupon.py)

## Scope

The grasper starts in contact, pulls obliquely and holds. The sequence has no
release phase. The image pairs were recorded at 30 Hz from a 480 Hz simulation,
with a 5 mm baseline and a resolution of 1920 × 1080 per eye. Each pair shares
one exposure time.

The examples reproduce selected measurements and local constitutive responses.
A new instrument path would require the scene solver and a new contact search.
These are synthetic research results without clinical calibration.

[Full protocol](notes/protocol.md) · [Exterior study](../colon/overview.md) · [Cite EndoForge](../CITATION.cff) · [Rights and provenance](../RIGHTS.md)
