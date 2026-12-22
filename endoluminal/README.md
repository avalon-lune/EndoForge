[EndoForge](../README.md) / Study 02 / Endoluminal colon

# What does a pixel follow?

A grasper pulls a mucosal fold in a synthetic transverse colon. The camera
stays still. One tissue point moves towards it by **1.342 mm** along the
optical axis. The left pixel that contained the point at frame 23 starts
seeing the grasper at frame 52.

You can check the change in depth, replay individual contacts and solve a
layered compression experiment on a CPU. The measurements come from a
96-frame stereo sequence. The compression test uses an independent specimen.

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
| Occlusion differs between eyes | Compare point 84100 at frames 41 and 42. The left camera gains sight of the point while the right camera keeps it in view. |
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
The example evaluates the rounded pad geometry at 860 recorded sites.

| Frame | Jaw 203 | Jaw 204 | Loaded sites |
|---:|---:|---:|---:|
| 23 | 33.678 mN | 33.680 mN | 149 + 303 |
| 95 | 36.092 mN | 35.645 mN | 132 + 276 |

[Reconstruct the contact loads](notes/contact.md) · [Read the contact law](mechanics/contact.py)

### What does loading speed change?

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

[Exterior experiments](../colon/README.md) · [Rights and provenance](../RIGHTS.md)
