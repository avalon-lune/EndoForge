[EndoForge](../../README.md) / Development history

# Six revisions of the exterior colon model

The central question changed as the simulator matured. Early work addressed abrupt release. Later revisions focused on how load travels between tissue regions and how to test that behavior across views and trajectories.

| Revision | Research question | Implementation |
|---|---|---|
| V5.1 | Why does the bowel snap back? | Ease tension before opening the jaws. Add Maxwell attachment memory and differential loading of the fold. |
| V6.0 | Why does the same tool produce different depressions? | Distribute pressure, vary local wall thickness and separate fast and slow recovery. |
| V7.0 | Which structures should move together? | Estimate supine equilibrium under gravity, refine the two-sided fold with directional fibers, and return local attachment forces to the host wall. |
| V7.1 | Does the geometry hold up from other angles? | Reinspect exposed edges, contact visibility and the relationship between the thin fold and its neighbors. |
| V7.2 | How does contact behave across repeated gestures? | Shorten individual maneuvers, track load on each jaw, release fully and check contact state before subsequent motions. |
| V7.2.1 | Can the wall deform further without changing the material law? | Change path, travel and roll for two pulls, recompute contact and extend the deep bed where more anatomy becomes visible. |

## Watch the model

[![EndoForge model film](../figures/endoforge.jpg)](../films/model-film.mp4)

The film uses original motion at 15 frames per second. Cuts separate studies. The opening shot shows the reference model. The next three shots show local wall traction, lifting a thin interloop fold and a second direction of wall traction.

| Film interval | Subject | Source time steps |
|---|---|---|
| 0.00–14.07 s | V7.0 reference motion | 0–210 |
| 14.07–24.07 s | V7.2.1 wall, first pull | 270–419 |
| 24.07–37.07 s | V7.2 fold contact | 330–524 |
| 37.07–47.07 s | V7.2.1 wall, oblique pull | 720–869 |

[Play the V5.1 and V7.0 comparison](../films/matched-traction.mp4). Both views use the same tool commands and camera trajectory. Watch how the lower tissue follows the fold, then how its silhouette evolves after the jaws open.

[Model anatomy](mechanics.md) · [Numerical experiments](experiments.md) · [Source guide](implementation.md)
