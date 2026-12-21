[EndoForge](../../README.md) / Model anatomy

# From the bowel loop to the fold

A grasper can lift one edge of a fold while a neighboring loop stays almost still. To model this, EndoForge assigns different mechanical roles to the tissue that carries the load, the material that deforms near contact and the surfaces that touch only temporarily.

![Clay, labeled geometry and rendered result at frame 180 of the V7.0 study.](../figures/layers.jpg)

*Three views of a single state. Color identifies modeled components. The highlighted fold is a synthetic interloop structure.*

## A supported reference pose

The modeled bowel is already arranged in a supine pose. Starting it in free fall would add a settling motion to a scene that already represents supported anatomy.

1. Estimate nonnegative pressures on the posterior support so that the prescribed vertical force and horizontal center of pressure agree.
2. Solve for a symmetric initial stress field that balances the remaining loads.
3. Reduce gravity to 80% and restore it incrementally to 100%. Allow the model to settle before applying the tool motion.

The full 80–100% reload produced a mass-weighted mean downward displacement of **2.740 mm** in the carrier. This measures sensitivity to load in an initialized model. A change in patient posture would require separate validation.

At initialization the model has 1,422 pairs of compression-only support samples. A pair can transmit pressure while closed and unload when its surfaces separate. Attachments have a separate, explicit load path.

## The geometric model

| Quantity | V7.0 reference |
|---|---:|
| Registered tissue components | 37 |
| Surface vertices across components | 1,195,052 |
| Surface triangles across components | 2,373,498 |
| Bulk generalized coordinates | 165 |
| Material samples in the contact model | 407,767 |
| Fold midsurface grid | 104 × 37 |
| Midsurface triangles | 7,416 |
| Interior bending hinges | 10,985 |
| Detailed fold surface | 30,778 vertices and 61,552 triangles |

These counts describe separate representations of the same scene. Contact samples, surface vertices and solver coordinates serve different purposes.

![Two faces and the fold thickness field.](../figures/fold.jpg)

The warm and cool faces show the two sides of one fold. Gold indicates the attachment region. In the thickness map, columns run along the fold and the downward direction runs from the root toward the free edge. The color bar gives model thickness in millimeters.

For each paired site, project the vector between the two faces onto the unit normal of the reference midsurface. The local thickness is the absolute projection, bounded below by 0.06 mm. Three values reach the numerical floor. The median is 0.478 mm and the maximum is 1.354 mm.

The shell carries self-weight, finite in-plane strain, bending, through-thickness stretch and two tension-only fiber families. The fibers act along and across the root-to-edge direction. The model approximates a peritoneum-like fold. It does not identify a histological layer in a patient.

## A moving section through the jaws

![A section fixed to the grasper during a lift.](../figures/contact.jpg)

Times below are measured from the start of the V7.2 fold simulation. The section is fixed at **y = −1.08 mm** in the instrument frame. Its x-axis runs toward the tip and z points toward the first jaw. A common scale is used for both axes. The illustrated plane moves through the tissue, so a contour at one instant may cross a different set of material points at the next.

| Phase | Time | Frame | Jaw 1 | Jaw 2 |
|---|---:|---:|---:|---:|
| Grasp | 24.27 s | 364 | 0.164 N | 0.164 N |
| Traction | 28.33 s | 425 | 0.220 N | 0.386 N |
| Before release | 33.20 s | 498 | 0.057 N | 0.076 N |
| After separation | 33.40 s | 501 | 0.000 N | 0.000 N |

The load is the model's total normal force on each jaw. A gap in this particular section can coexist with contact elsewhere. The [section coordinates](jaw-sections.json) include all four instants in millimeters. Each polyline joins consecutive intersections of native surface triangles with the plane.

### How the local force returns to the wall

The tool and carrier solve contact at 480 Hz. Fine tissue updates aggregate contact over their own interval. Opposing pressure drives compression of the fold. Tangential load can stretch and wrinkle it.

At the root, the solver removes preload and maps incremental reactions onto the host patch. It subtracts the resultant force and moment already represented in the bulk motion. Of 1,295 active attachment sites, 1,082 fall inside the refined patch. The remaining sites retain carrier support.

The partitioned scheme first advances the bulk motion and then solves local response. It does not iterate the corrected wall and carrier to convergence within the same time step.

## Viscoelastic response

A Maxwell element introduces a delayed attachment response. For a spring of stiffness *k* and relaxation time *τ*, the implicit update gives an effective stiffness of `k / (1 + Δt / τ)`. This affects the compliance seen by the contact solver.

The local wall has separate fast and slow Kelvin branches. Their time constants depend on the thickness ratio. The state evolves from the history of the material patch, which lets an indentation persist for a short time after jaw force has fallen to zero.

## Optics under deformation

The wet-surface model evolves on the mesh. Edge flux changes with pressure, curvature and gravity. Rendering uses the resulting film state to change surface normals and the clear-coat response. It does not move tissue vertices. A separate material pass provides the vascular pattern.

In a five-instant optical control, dynamic and frozen film states used the same deformed geometry. The mean absolute RGB difference was 0.275 intensity levels across ten views. A repeat render differed by 0.094 levels. This supports a measurable appearance change under the tested settings. It does not quantify perceptual preference.

[Platform architecture](architecture.md) · [Implementation guide](implementation.md) · [Numerical experiments](experiments.md)
