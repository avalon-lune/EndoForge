[EndoForge](../../README.md) / Research archive

# Model history and matched studies

The [platform overview](../../README.md) describes the model and its reusable tools. This archive records how the exterior colon study evolved and which measurements support individual design choices.

## Exterior colon

| Record | Contents |
|---|---|
| [Development history](history.md) | Six revisions from V5.1 to V7.2.1 and the source ranges of the film |
| [Numerical studies](experiments.md) | Indentation, fold recovery, load transfer, traction and sensitivity to the integration step |
| [Matched film](../films/comparison.md) | Two models driven by the same prescribed grasp and camera motion |
| [Source cross-reference](implementation.md) | Correspondence between the research scene and public numerical studies |

[![Two views at frame 172. Lower tissue mean RMS displacement over frames 172 through 180 is 11.753 mm in V5.1 and 8.451 mm in V7.0.](../figures/archive.jpg)](../films/comparison.md)

### What changed beneath the fold?

The matched study follows material points on the fold and the tissue underneath it. The grasped region travels a similar distance in both runs. Motion in the lower region falls by **28.1%** in the revised simulation. The result belongs to this movement and these regions.

[Watch both views](../films/comparison.md) · [Original annotated loop](../figures/matched.webp) · [Read the measurements](experiments.md) · [Inspect the original table](contact-motion.csv)

## Two directions of traction

The [archived traction plate](../figures/traction.jpg) and [matched measurements](experiments.md) document how two prescribed paths changed. Use the [measurement script](../validation/evidence.py) to recompute the published summaries.

## Earlier organ study

The [gallbladder project](https://github.com/avalon-lune/EndoForge/blob/e2108f0bc7f4aa88df417770428cc62bf32026d4/README.md) has its own setup, assets and terms. Its documentation remains available at the original revision.

[Browse the earlier source tree](https://github.com/avalon-lune/EndoForge/tree/e2108f0bc7f4aa88df417770428cc62bf32026d4) · [Component inventory](https://github.com/avalon-lune/EndoForge/blob/e2108f0bc7f4aa88df417770428cc62bf32026d4/docs/THIRD_PARTY.md)
