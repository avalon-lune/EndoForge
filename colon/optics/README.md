# Transport of a surface film

[SurfaceFilm](film.py) keeps a volume of liquid and a delayed pressure response at each material vertex. Each edge transfers volume between its two endpoints. The film changes the optical normal and leaves the positions, connectivity and mechanical loads alone. Both cameras can therefore reuse one result for each instant.

## A single loading interval

```python
from colon.examples.fold import specimen
from colon.optics.film import SurfaceFilm

section, grid, _, _ = specimen()
x = section.mid_mm
film = SurfaceFilm(x, section.faces, depth_um=39)
initial = film.advance(x, 0)
load = film.footprint(grid[12, -1], force_N=0.02, radius_mm=1.8)
frame = film.advance(x, 1 / 15, load)
print(frame.volume_mm3.sum() - initial.volume_mm3.sum())
print(frame.area_mm2 @ frame.pressure_kPa / 1000)
```

The first number measures the change in liquid inventory. The second recovers the input force in newtons. For simultaneous contacts, add their footprint arrays before calling `advance`. Supply each new geometry in the original vertex order. Use a mesh with welded material vertices, consistent winding and no isolated nodes. Disconnected components exchange no liquid, even across narrow physical gaps. Keep separate rendering vertices for UV seams downstream.

`opening_mm` optionally specifies a supported opening pose different from the material reference. The opening pressure potential is subtracted once so a stationary, unloaded opening remains stationary. Set `initial_um` to supply a scalar or per-vertex height profile. By default a smooth function of reference position and signed curvature sets the profile.

## Update and observables

1. Assign one third of the current triangle area to each corner. Spread a load from its seed along reference mesh edges, weighting by reference area and a compact radial footprint. Divide the resulting nodal force by current area and multiply by 1000 for kPa.
2. Relax the squeeze response toward `p / (24 + p)` with a time constant of 0.075 s during loading and 0.32 s during release.
3. Form a potential from excess height, curvature change, squeeze and relative area. A gravity term adds `0.105` times the change in vertical position in millimeters by default. Only edge differences enter the flux. Translating the whole patch adds no gravity gradient.
4. Compute all signed transfers from the same pre-update volumes. Each transfer uses the cubed relative wetness, the current edge stretch and the available capacity at both ends. The sum of capacities incident on a vertex cannot exceed its initial volume. The new volume stays within 0.16 to 2.5 times its initial value. Current area determines the resulting height.
5. Project the gradient of height plus apparent relief into the tangent plane and smoothly bound normal tilt to 3°. Relief changes the shading gradient independently of the volume balance.

`FilmFrame` contains `area_mm2`, `volume_mm3`, `height_um`, `pressure_kPa`, `squeeze`, signed `net_flux_mm3` over the interval, `relief_um`, `normal` and `wet_normal`. The [vertex adapter](../unreal/README.md) quantizes only the rendering records. Full-precision diagnostic fields remain available.

## Technical origin and scope

This independent NumPy formulation uses the transport equations from EndoForge `Source/WetV30/wet_v30.cpp` and the opening compensation and gravity terms described in `Source/Optics70`. The implementation computes normals from triangles, accepts explicit mesh seeds and uses analytic waves for the material pattern. The native implementation uses authored frames and a different procedural field. Numerical results from these two implementations can differ.

The film is an appearance model with closed boundaries. It excludes evaporation, external supply, droplets, bridges between sheets and feedback to the mechanical solver. Effective pressure is a rendering input. In the [fold demonstration](../examples/fold.py), a smooth interpolation connects the resting and solved poses over fifteen optical updates. The grasp resultant sets a scalar footprint for illustration. The interpolation and pressure proxy have no clinical calibration.
