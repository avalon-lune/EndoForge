[EndoForge](../../README.md) / Validation

# Distinguishing local deformation from a moving field of view

The [measurement code](motion.py) works on corresponding vertices in
millimeters. Use a triangle mesh with consistent winding and shared indices
along genuine material seams. Keep detached tissues separate, even if they
touch. The following example moves only a small central region of an analytic
wall. Run it from the repository root.

```python
import numpy as np
from colon.validation.motion import WallStudy, shape_residual

x, y = np.meshgrid(np.arange(-24, 25), np.arange(-24, 25))
u = np.stack((x, y, 0.004 * y**2), axis=-1).reshape(-1, 3)
base = np.arange(x.size).reshape(x.shape)[:-1, :-1].reshape(-1, 1)
tri = np.vstack((base + [0, 1, 50], base + [0, 50, 49]))
v = u.copy()
v[:, 2] += 4 * np.maximum(0, 1 - (u[:, 0]**2 + u[:, 1]**2) / 64)**2
wall = WallStudy(u, tri, site_mm=[0, 0, 0])
result = wall.measure(u, v, threshold_mm=0.4)
print(result.p90_mm, result.connected_area_mm2, shape_residual(u, v, tri))
```

Only the connected surface containing the reference face participates in the
ring fit. If another component lies close to the site, pass `target_face=`
with the index of the intended triangle inside the 2 mm seed. By default
the nearest rest-face centroid selects the tissue. Split unrelated structures
before analysis if the mesh joins them through an artificial bridge.

The fit uses rest-area weights and admits rotations with determinant +1.
The core contains faces within 5 mm of the material site. The reference ring
spans 13 to 25 mm. Displacement thresholds and the strain or bending test are
applied within a 13 mm radius. The retained component maximizes the rest
area inside the seed. No image-space mask enters this measurement.

The demonstration uses an illustrative cutoff. In the
[matched study](../notes/experiments.md), the cutoff is defined once from
the baseline and carried to the revised motion. The supplied tables let
readers reproduce summaries of the measured runs. Recomputing per-face
measurements requires the corresponding full mesh states.

## Checks

| Command | Question |
|---|---|
| `python -m colon.validation.evidence` | Do the CSV windows, section times and numerical claims agree? |
| `python -m unittest discover -s colon/tests -p "test_motion.py"` | Does the measurement reject rigid motion, disconnected neighbors and malformed evidence? |
| [Native comparison](../native/README.md) | Do analytic active sets and projected iterations agree for two contacts? |

All reported differences are simulation measurements. A clinical model
would require independent physical observations under matched conditions.
