[Endoluminal study](../README.md) / Stereo measurements

# What does a fixed pixel follow?

At frame 23 a point on the mucosa projects inside left pixel (1160, 584).
The grasper pulls the fold. By frame 52 the same pixel sees a jaw, while both
eyes still see the tissue point elsewhere in the image.

Run from the repository root with Python 3.10 or later. This example uses
only the standard library.

```sh
python -m endoluminal.measurement
python -m endoluminal.measurement --frame 41
python -m endoluminal.measurement --frame 42
python -m unittest endoluminal.tests.test_measurement
```

## Two events, ten frames apart

| Frame | Point 78778, left Z (mm) | Fixed left pixel, object and Z (mm) | Point 84100, first object on the left |
| ---: | ---: | --- | --- |
| 23 | 20.344522 | Mucosa 110 · 20.343108 | Jaw 203 |
| 41 | 20.012156 | Mucosa 110 · 20.209765 | Jaw 203 |
| 42 | 19.966527 | Mucosa 110 · 20.192340 | Mucosa 110 |
| 51 | 19.505629 | Mucosa 110 · 20.346593 | Mucosa 110 |
| 52 | 19.455414 | Jaw 203 · 19.576563 | Mucosa 110 |
| 95 | 19.002605 | Jaw 203 · 18.649334 | Mucosa 110 |

**Frame 42.** Jaw 203 blocks the left view of point 84100 through frame 41.
At frame 41 the first surface lies at 19.696226 mm and the tissue point behind
it lies at 20.669431 mm. Frame 42 is the first shared view of this point.
The right eye sees it in all 96 frames.

**Frame 52.** The fixed left pixel switches from mucosa to jaw 203.
The tissue point 78778 remains visible to both eyes throughout. Its change in
axial depth from frame 23 to 95 is **−1.341916 mm**, computed as
`1000 * (Z95 - Z23)` from the unrounded values in metres. A negative change
means the point moved closer along the camera's optical axis.

```python
from endoluminal.measurement import load_frames, measure

frames = load_frames()
result = measure(frames)
print(f"{result.delta_z_mm:.6f} mm")
for k in (41, 42):
    point = frames[k].point_84100
    print(k, point.z_m, point.left.first_z_m, point.stereo_z_m)
```

## Read the three tables

Each file contains one row per frame. Frame `k` runs from 0 through 95.
Both cameras expose at `time_s = k / 30`. The 480 Hz recording clock uses
`nominal_tick = 16 * k`. The solver completed 480 steps before recording
began. Including those steps in the exposure clock would shift every frame
by one second.

- [Point 78778](../fixtures/measurement/track_78778.csv) and
  [point 84100](../fixtures/measurement/track_84100.csv) follow the same
  two material samples through the sequence. Each row gives the sample ID,
  projected coordinates and tissue depth `left_z_m`. Each eye separately
  records visibility, the first object's ID and its axial depth. The two
  eyes have the same vertical projection and axial coordinate in this
  rectified camera pair.
- [Fixed pixel](../fixtures/measurement/pixel_1160_584.csv) gives the left
  depth and object ID sampled directly from the simulation's image arrays at
  `[584, 1160]`. Pixel centres are at `(x + 0.5, y + 0.5)`. At frame 23
  point 78778 projects to (1160.969476, 584.160610), slightly away from the
  pixel centre. The two depths therefore differ even in the reference frame.

Each eye has 1920 × 1080 pixels. Camera axes point right, down and forward.
The principal point is (960, 540) px, the focal length is
`f = 1226.4993769248488` px and the baseline is `B = 0.005` m.
For a point visible to both eyes the example recovers axial depth in metres
as `f * B / (left_u_px - right_u_px)`. The simulation supplies continuous
projections even behind the jaw. The API returns `None` for stereo depth
when either eye lacks a view and retains the tissue point's geometric Z.

## Scope and checks

These are selected readings from one synthetic traction sequence. The
reader checks clocks, projection geometry and first-hit consistency. It
accepts depths from 1 to 100 mm as a unit check for these tables. Only
point 84100 can be occluded here, and only in the left view. Other scenes
can include self-occlusion, where an object ID alone cannot establish
visibility.

The [tests](../tests/test_measurement.py) compare frame numbers and IDs
exactly and allow an absolute difference of 0.000001 mm for the depth change.
This tolerance measures numerical agreement when reading the tables.
The example uses recorded first hits and projections. It does not solve
the tissue mechanics, repeat the mesh intersections or estimate clinical
accuracy.

See [rights and provenance](../../RIGHTS.md) for the separate terms covering
the Python source and the measurement tables.
