[Endoluminal study](../README.md) / Two-frame geometry

# Reconstruct a material point from its triangle

The [two-frame geometry download](https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-stereo-geometry.zip) supplies two synthetic exposures and their common
calibration. It lets you test the measurements independently of the example CSVs.
The reader checks seven NumPy archives against pinned digests before loading
them. It uses Python 3.10 or later and NumPy 2.x on a CPU.

Unpack the geometry ZIP and run the following **inside its top-level folder**.

```sh
python -m pip install -r requirements.txt
python reader/portable.py --frame 23 --sample 78778
python reader/portable.py --frame 95 --sample 78778
python reader/portable.py --frame 23 --sample 84100
```

From a source checkout, use `python -m endoluminal.reader.portable --root PATH`
with the same frame and sample arguments. Supply the extracted folder that contains
`views/` and `tracks/`.

| Input | Quantity to check |
|---|---|
| 78778 at 23 | Left axial depth 20.344522 mm |
| 78778 at 95 | Left axial depth 19.002605 mm |
| 84100 at 23 | First object 203 in the left eye and 110 in the right eye |
| 93400 at 23 | Left sightline meets face 24687 before the target face 25716. Both belong to object 110. |

## What the reader does

1. Bind all 99,120 material samples to the stored surface triangles. Check their
   weighted positions against the recorded world coordinates.
2. Apply the world-to-camera transforms and the two calibration matrices.
   Compare both axial depths and the in-view projections against the stored
   arrays. The arrays use metres and include single-precision quantities.
3. For the selected in-view sample, trace the continuous line of sight through
   each eye and compare the first object's ID and depth. The ray's camera-space
   z component is one, so its parameter gives axial depth in metres. The
   output converts lengths to millimetres.

The reader computes the sensor bounds independently. For an in-view sample it
checks the recorded status against the first triangle and component on the
ray. Matching object IDs alone cannot rule out self-occlusion. A point behind
a jaw still has a 3D position. The first-hit depth then describes the jaw.
Object 110 denotes the wall. The instrument uses IDs 201 through 204.

Only frames **23 and 95** are available in this extract. Use the separate
[time series](../measurement/README.md) for the 96 observations. The extract
does not contain the full volume mesh, native solver, movies or image sequence.

[Code](portable.py) · [Data terms](../../RIGHTS.md)
