# How much load does each jaw carry?

At frame 23, jaw 204 has more than twice as many loaded sites as jaw 203.
Their normal loads differ by just **0.0023 mN**. Sites can represent
different areas of unloaded tissue, and the pressure depends on how
closely that tissue approaches the pad.

Run the [replay](../examples/replay_contact.py) and its [tests](../tests/test_contact.py)
from the repository root with Python and NumPy.

```sh
python -m endoluminal.examples.replay_contact
python -m unittest endoluminal.tests.test_contact
```

| Frame | Jaw | Loaded sites | Reference area (mm²) | Mean pressure (kPa) | Normal load (mN) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 23 | 203 | 149 | 1.006729 | 33.453 | 33.677697 |
| 23 | 204 | 303 | 1.201646 | 28.028 | 33.680015 |
| 95 | 203 | 132 | 0.920105 | 39.226 | 36.092218 |
| 95 | 204 | 276 | 1.225430 | 29.088 | 35.645363 |

For jaw 203 the loaded reference area decreases by 8.6% between the two
frames. Mean pressure rises by 17.3%, so normal load increases by 7.2%.
The sites also change. Only 67 material IDs on jaw 203 and 157 on jaw 204
appear on the same jaw at both endpoints. Two snapshots cannot establish
whether a site remained loaded throughout the pull.

## What the replay reads

The two snapshots come from a single synthetic endoluminal traction sequence.
Frames are zero-based at 30 Hz. Frame 23 precedes the pull and frame 95
samples the final hold. The recorded values retain double precision.

- [sites.csv](../fixtures/contact/sites.csv) contains 860 rows. Each is an
  active surface quadrature point identified by frame, jaw and material track.
  The world coordinates are in metres. The area weight is the portion of
  unloaded tissue represented by the point, in square metres.
- [poses.json](../fixtures/contact/poses.json) stores jaw-to-world transforms
  and the observed angle between the jaws, in radians. The measured opening
  is 18.325° in frame 23 and 16.599° in frame 95. Each pose already includes
  the rotation of its leaf under load.
- The replay compares its results with the recorded gap and normal load in
  each CSV row and the count, area and load for each jaw in the JSON file.
  The [contact calculation](../mechanics/contact.py) takes only coordinates,
  area weights, a jaw ID and its pose.

## From a world point to a gap

Use column vectors below. For a pose with rotation $R$ and translation $t$
in metres, a world point $x$ maps to jaw coordinates in millimetres as
$q = 1000 R^\top(x-t)$. Both jaws share a hinge. The replay verifies
that $R_{204}^\top R_{203}$ is a rotation about the hinge's positive
$y$ axis through the full observed opening.

The contact pad is a cuboid enlarged by a ball of radius $r=0.31$ mm.
Its core has half-lengths $h=(0.08,0.48,0.68)$ mm. Let $s=+1$ for jaw
203 and $s=-1$ for jaw 204. The pad has a fixed inward inclination of 11°,
with pad-to-jaw rotation $B=R_y(-s\,11^\circ)$. The midpoint of the
core's distal medial edge has coordinates $a=(s\,0.355,0,6.33)$ mm in
the jaw and $b=(-s\,0.08,0,0.68)$ mm in the pad.

$$
u = B^\top(q-a)+b,\qquad e = |u|-h
$$

$$
d = \left\|\max(e,0)\right\|_2 + \min\left(\max_j e_j,0\right) - r
$$

The first maximum acts component by component. This distance treats the
faces, rounded edges and corners continuously. Points inside the pad
have negative signed distance.

## From a gap to a load

The activation distance is $d_0=0.063$ mm. The stiffness parameter is
$k=2.1$ N/mm³. For each valid gap $d_i$ the pressure in N/mm² and the
scalar normal load on one jaw in newtons are

$$
p_i = k d_0 \max\left(0,\frac{d_0}{d_i}-1\right),
\qquad F = \sum_i p_i A_i .
$$

Multiply each recorded area by $10^6$ to obtain $A_i$ in mm². The table
reports $1000 F$ in mN and $1000 F / \sum_i A_i$ in kPa. Pressure vanishes
at and beyond the activation distance. The simulation rejects gaps below
0.00015 mm, and the replay rejects such inputs before division.

For example, material point **79383** on jaw 203 in frame 23 has a gap
of 0.03728054 mm and represents 0.00639174 mm². Its nominal pressure of
0.09127240 N/mm² contributes **0.583389 mN** to the jaw load.

## What the comparison establishes

Every listed site must be active and the counts must match exactly. The
absolute tolerances are $10^{-8}$ mm for each gap, $10^{-8}$ N for each site
and jaw load, and $10^{-10}$ mm² for each jaw's reference area. The command
prints the maximum observed errors. Last digits can vary with floating-point
evaluation order.

Agreement checks the geometry and integration at the recorded states. The
scalar sum excludes tangential friction and does not give the net force
vector on the grasper. Changing a pose would require a new contact search
and a new tissue solve. Local pressure peaks depend on spatial resolution.
These synthetic values have no clinical force calibration.

See the [repository rights statement](../../RIGHTS.md) for use of the synthetic data.
