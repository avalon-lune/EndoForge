[Endoluminal study](../README.md) / Experimental protocol

# From jaw contact to stereo depth

A grasper pulls the shoulder of a semilunar fold towards a fixed stereo
camera. The midpoint between the jaw tips moves **1.830 mm**. The initially
loaded tissue lifts **1.494 mm** relative to the surrounding wall. Its axial
depth changes by **−1.356 mm**. How do these three measurements differ?

## The wall and the instrument

The synthetic transverse colon segment spans the full circumference
and measures 107.49 mm along its centerline. The fold is continuous with
the wall. The mesh connects the mucosal and outer surfaces through 13,256
columns of nine nodes each. The eight numerical intervals use four groups
of material coefficients.

The wall contains 119,304 nodes and 632,448 linear tetrahedra. Each group
of three tetrahedra shares a stabilized pressure variable. The solver
advances 553 reduced tissue coordinates under gravity, posterior support
and a nominal luminal pressure of 800 Pa. Fibers recruit as they stretch.
Fast and slow relaxation let the tissue keep moving during a hold.

A spring closes the jaws. The pads exert pressure at positive gaps below
0.063 mm. Friction transfers tangential load while allowing slip. Both pads
carry load at all 1,521 accepted states from the first exposure through
the last.

## From solver steps to camera frames

The 480 Hz solver establishes the grip during one second of preparation.
Both cameras expose every 16 steps. Frame `k` samples accepted step
`480 + 16 * k` at `k / 30` seconds.

| Frames, inclusive | Instrument motion |
|---|---|
| 0–23 | Maintain the grip. Frame 23 defines the material reference. |
| 24–71 | Begin at zero travel and pull obliquely towards the camera. |
| 72–95 | Hold the hinge at the commanded 1.850 mm travel. |

The last exposure occurs at 3.1667 s. The 96 pairs play for 3.20 s at
30 frames per second. The recording ends with the grip still engaged.

Mitsuba 3 and Dr.Jit render two 1920 × 1080 views from a rectified
pinhole pair with a 5 mm baseline. A separate geometric query
returns the first surface along each pixel-center ray. Depth is the
camera’s forward coordinate Z. A material point retains its own Z
even when the ray hits a jaw first.

## Why the same 452 sites have two areas

The 452 contact samples, or quadrature sites, loaded at frame 23 represent
**2.208 mm²** of unloaded wall. The [contact replay](contact.md) multiplies
each site’s nominal pressure by its unloaded area, then sums the scalar
normal loads per jaw.
The same sites cover **2.491 mm²** on the deformed surface at frame 23.
Those deformed areas weight the motion measurements.

The jaw-tip measurement gives net displacement from frame 23 to 95.
For tissue, we follow all 452 points from frame 23, including hidden
points. We take the area-weighted median in each frame, then the median
of those values over frames 88–95.

| Tissue quantity | Definition | Result |
|---|---|---:|
| Displacement | Length of the 3D displacement vector | 1.700 mm |
| Lift | Remove rigid motion fitted to an 8–15 mm ring around the loaded patch, then project onto the moving local normal facing the lumen | 1.494 mm |
| Axial change | Current Z minus frame-23 Z | −1.356 mm |

## Which points can both cameras measure?

Of 99,120 material samples, 43,485 lie within 8 mm of the initial contact
along the frame-23 surface. For 12,453 of these, both eyes support strict
interpolation in every frame from 23 through 95. This covers **36.68% of
the nearby area**. Sampling is denser near the grasp.

The first triangle hit must match the material point’s triangle. Every
pixel with nonzero bilinear weight must pass the tissue mask’s boundary
checks and lie on that triangle. Eleven of the 452 loaded samples remain
geometrically visible to both eyes throughout. None passes every
interpolation check.

## Can a small average hide missed motion?

A diagnostic prediction holds each point at its frame-23 depth, so it
predicts zero change. For each point we compare the median left-eye Z in
frames 16–23 with the median in frames 88–95. The continuous sightline
must hit the target triangle first at frame 23 and in at least six frames
per window.

| Group | Share of group area compared | Area-weighted mean absolute error in depth change |
|---|---:|---:|
| All mucosa | 11.17% | 0.118 mm |
| High motion | 43.82% | 0.809 mm |

To define high motion, rank nearby points by peak 3D displacement from
frame 23 over the sequence. Take the highest quarter by reference area.
The wider average hides much of the error near the grasp.

## Numerical sensitivity and scope

These sensitivity checks come from the original full-scene solves.
The public examples do not repeat those solves.

A zero-travel control gave −0.0024 mm lift. For the 1.850 mm pull,
doubling the solver rate to 960 Hz changed final lift by 0.0025%.
Refining the mesh to 698,304 tetrahedra changed it by 0.371%. These
comparisons sample the ring at triangle centroids. The motion table
uses finer samples within triangles.

Under mesh refinement, peak normal loads differed by 1.22% and 1.86%
for jaws 203 and 204. The corresponding peak-pressure histories differed
by 28.47% and 7.04% in relative L² norm. In the original mesh, 63 elements
reached principal stretches below 0.5 or above 2. These are numerical
warnings. The model has no rupture law or clinical force calibration.

The public code examines [trajectories](../measurement/README.md),
[geometry at two exposures](../reader/README.md) and individual contacts.
The [compression experiment](compression.md) solves a separate flat specimen.
Recreating the sequence requires the full scene, solver and renderer.
See [data terms](../../RIGHTS.md).
