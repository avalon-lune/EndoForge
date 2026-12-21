[EndoForge](../../README.md) / [Numerical studies](../README.md) / [Motion analysis](../validation/README.md)

# Measure a wall lift while a neighboring layer slides

[WallStudy](../validation/motion.py) measures local deformation on one connected
surface. Two saddle-shaped sheets start 5 mm apart along *z* on a 1 mm grid.
The upper sheet’s central lift (*z*) varies independently of the lower
sheet’s slide (*x*).

Run the following code from the repository root after [setting up NumPy](../README.md).

```python
import numpy as np
from colon.validation.motion import WallStudy

n = 53
y, x = np.indices((n, n)) - n // 2
wall = np.stack((x, y, 0.005*x**2 - 0.003*y**2), axis=-1).reshape(-1, 3)
i = np.arange(n*n).reshape(n, n)[:-1, :-1].reshape(-1, 1)
tri = np.vstack((i + [0, 1, n+1], i + [0, n+1, n]))
rest = np.vstack((wall, wall - [0, 0, 5]))
faces = np.vstack((tri, tri + len(wall)))
seed = np.flatnonzero(tri[:, 0] == len(wall) // 2)[0]
study = WallStudy(rest, faces, site_mm=[0, 0, 0], target_face=seed)
bump = np.maximum(0, 1 - (x/7)**2 - (y/9)**2)**2

for lift, slide in [(0, 0), (0, 8), (3, 0), (3, 8)]:
    moved = rest.copy()
    moved[:len(wall), 2] += lift * bump.ravel()
    moved[len(wall):, 0] += slide
    m = study.measure(rest, moved, threshold_mm=0.4)
    print(lift, slide, round(m.p90_mm, 3), round(m.connected_area_mm2, 3))
```

## Read the measurements

![Selected triangles on the upper sheet, with a nominal reference ring and a section through the two disconnected surfaces.](../figures/porting.jpg)

The left panel maps the selected faces onto the reference plane. The outer band illustrates the alignment ring. The white circle marks the nominal 5 mm core. The section on the right shows the case with both motions applied.

| Center lift (mm) | Lower slide (mm) | Local P90 (mm) | Connected area (mm²) |
| ---: | ---: | ---: | ---: |
| 0 | 0 | 0.000 | 0.000 |
| 0 | 8 | 0.000 | 0.000 |
| 3 | 0 | 2.716 | 126.079 |
| 3 | 8 | 2.716 | 126.079 |

The 8 mm slide leaves both measurements unchanged. Only the target sheet
contributes to rigid alignment. Local P90 is the 90th percentile of triangle
centroid displacement within 5 mm of the site, weighted by rest area.
It can differ from the lift at a single vertex.

Within 13 mm, triangles must pass both the displacement cutoff (here 0.4 mm)
and a deformation test (strain ≥ 5% or bending ≥ 2°). The edge-connected
patch covering the most rest area inside the 2 mm seed contributes its
entire rest area.
Neither sheet exerts forces on the other.

## Adapt the example

Preserve vertex order and consistent winding. Share indices along material
seams and keep detached layers separate. Choose a target face with its rest
centroid within 2 mm of the site. The 13–25 mm reference ring needs at
least three noncollinear face centroids for rigid alignment.

**Elasticity.** [Pair matching vertices](../model/section.py) on opposite
faces of one sheet. [`Shell.solve`](../model/shell.py) computes its equilibrium
midsurface. Each detached sheet needs its own thickness data.

**Optics.** Pass one skin from `Shell.skins` and its triangles to
[`SurfaceFilm`](../optics/film.py). Call `advance` with that skin’s successive
positions in millimeters and time steps in seconds. The film changes shading
normals without feeding forces back into the shell.
