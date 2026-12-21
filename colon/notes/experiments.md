[EndoForge](../../README.md) / Experiments

# Measuring motion in material coordinates

A tissue point can move because the entire loop moves, because the point stretches relative to its neighbors, or both. The following tests keep these quantities separate. Each comparison uses a specific scene and loading path.

## Unloading and recovery

The V5.1 study changed two factors independently. The response is the peak single-frame root-mean-square (RMS) displacement of the central loop across frames 180–210. Smaller values indicate a less abrupt change between successive poses.

| Unloading command | Mechanical setting | Peak RMS step |
|---|---|---:|
| Original | V5.0 | 5.718 mm |
| Original | V5.1 | 5.147 mm |
| Revised | V5.0 | 3.992 mm |
| Revised | V5.1 | 3.506 mm |

The command change had a larger effect than the isolated mechanical change in this test. Tension was reduced before the jaws opened. The crossed conditions were diagnostic runs.

## Thickness and indentation

Under the same 0.18 N load, two fixed-base sites indented 0.98 and 1.80 mm. Their assigned wall thicknesses were approximately 1.56 and 1.11 mm. Setting both thicknesses to 1.45 mm reduced the difference in indentation to approximately 0.03 mm. The model can distinguish a thick supported region from a thinner, more compliant one.

![Press-center indentation across three revisions.](../figures/indentation.png)

| Center indentation | V5.1 | V6.0 | V7.0 |
|---|---:|---:|---:|
| F85 | 5.986 mm | 6.601 mm | 7.086 mm |
| F94 | 0.644 mm | 1.149 mm | 1.216 mm |
| F95 | 1.434 mm | 0.987 mm | 0.963 mm |
| Change from F94 to F95 | +0.790 mm | −0.163 mm | −0.254 mm |

Changes are calculated before the displayed depths are rounded. Positive change indicates a deeper depression. V7.0 still shows a small increase from F95 to F96. [Per-frame observations](contact-motion.csv)

## Where the motion goes

[![Synchronized V5.1 and V7.0 comparison.](../figures/transfer.jpg)](../films/matched-traction.mp4)

Use the same tracked regions and F154 reference in each release. Compute the RMS displacement within each region at a given frame, then average those values over F172–180.

| Region | V5.1 | V7.0 | Relative change |
|---|---:|---:|---:|
| Mapped grasped fold | 15.992 mm | 15.821 mm | −1.07% |
| Lower tissue | 11.753 mm | 8.451 mm | −28.10% |

These values include bulk motion. For the separate whole-fold recovery test, fit a translation and proper rotation to surface 36 at each instant. Use F154 as the reference and weight vertices by the incident reference triangle area. Track the remaining RMS distance. Define recovery as the first observation at or below 10% of the F184 residual for that version.

| Version | Residual at F184 | Residual at F187 | First crossing | Time at 15 Hz |
|---|---:|---:|---:|---:|
| V5.1 | 1.219 mm | 0.436 mm | F196 | 0.80 s |
| V6.0 | 1.261 mm | 0.482 mm | F198 | 0.93 s |
| V7.0 | 1.425 mm | 0.655 mm | F200 | 1.07 s |

The measured tail is longer in this experiment. Multiple model features changed together. This test cannot isolate the contribution of a single viscosity parameter. [Whole-fold residuals](fold-recovery.csv)

## Larger wall excursions

![The two pulls at matched scale and frame. The original trajectory is on the left and the revised trajectory is on the right.](../figures/wall-pairs.jpg)

*Left, V7.2. Right, V7.2.1. The rows show two directions of traction on the outer wall. All four images use the same crop.*

The tool follows a revised path with increased travel and a change in orientation. The material law stays fixed. An extension to the deep support surface covers a newly exposed background region. The measurement is restricted to the outer wall.

1. Fit translation and rotation using a 13–25 mm reference ring. Weight the fit by reference face area.
2. Within 5 mm of the contact site, compute the area-weighted 90th percentile of residual displacement.
3. Fix the displacement threshold at 60% of the original five-frame median P90 for each pull. This gives 2.388 and 1.599 mm respectively.
4. Within 13 mm of the contact site, select faces that meet the displacement threshold and either have a one-ring area-weighted mean absolute principal strain of at least 5% or a shared-edge dihedral change of at least 2°. Keep the edge-connected component with the greatest reference area inside the 2 mm seed region.
5. Sum undeformed face areas and take five-frame medians. The two experiments use F291 and F736 as references and F317–321 and F764–768 as assessment windows.

| Measure | First pull | Oblique pull |
|---|---:|---:|
| Local P90, V7.2 → V7.2.1 | 3.980 → 5.754 mm | 2.666 → 3.891 mm |
| Relative change | **+44.56%** | **+45.96%** |
| Connected material area | 246.29 → 470.96 mm² | 317.89 → 463.89 mm² |
| Relative change | **+91.22%** | **+45.92%** |

Percentages use unrounded medians. The areas refer to the undeformed surface of the synthetic model. Changing the threshold changes the result. At 48% of the baseline P90, the corresponding gains are 43.92% and 32.88%. At 72% they are 197.01% and 51.09%. The cutoff is held fixed within each old–new comparison.

A single marker can travel with the whole organ. Local residual P90 measures displacement after the motion of the reference ring has been removed. [Wall measurements](wall-pulls.csv)

## Numerical sensitivity

The time-step study repeats six isolated V7.2 command windows with fresh equilibrium at each rate. It uses the same material sites contacted in the 480 Hz runs and compares their positions at 15 Hz against 960 Hz runs. The metric includes the carrier and local response before the separate visual shell pass.

| Site and motion | Peak marker difference | Relative L1 difference in jaw normal impulse |
|---|---:|---:|
| Wall, indentation | 0.0110 mm | 0.974% |
| Wall, first grasp | 0.0168 mm | 0.811% |
| Wall, second grasp | 0.0124 mm | 0.634% |
| Fold, indentation | 0.0100 mm | 1.225% |
| Fold, first grasp | 0.1358 mm | 0.804% |
| Fold, second grasp | 0.0209 mm | 0.095% |

The largest position difference occurred on the first fold grasp. These checks quantify time-step sensitivity under specific conditions. They do not measure biological accuracy. [Full precision](time-step.csv)

An independent mixed displacement–pressure finite element specimen also tested in-plane mesh refinement. The relative change in local shoulder thinning was 10.37%, then 4.36%, then 2.81%. Only the last two refinements met the 5% threshold. These results apply to the specimen.

## Recalculate the headline comparisons

From the repository root, run `python -m colon.validation.evidence` to check all four tables and the [four jaw sections](jaw-sections.json). The [measurement guide](../validation/README.md) includes a worked example for a new surface. The [two-site check](../native/README.md) compares independent numerical solvers.

The linked CSV files contain selected numerical measurements. Run the following example from this notes directory using Python 3. It recomputes the summary statistics from those measurements.

```python
import csv
from statistics import mean, median

def rows(name):
    with open(name, encoding="utf-8", newline="") as source:
        return list(csv.DictReader(source))

motion = rows("contact-motion.csv")
def lower(version):
    return mean(float(r["lower_tissue_rms_mm"]) for r in motion
                if r["version"] == version and 172 <= int(r["frame"]) <= 180)

print(round(100 * (lower("7.0") / lower("5.1") - 1), 2))
# -28.10 percent

recovery = rows("fold-recovery.csv")
for version in ["5.1", "6.0", "7.0"]:
    curve = {int(r["frame"]): float(r["residual_mm"])
             for r in recovery if r["version"] == version}
    first = min(k for k, v in curve.items() if v <= 0.1 * curve[184])
    print(version, round((first - 184) / 15, 2))

wall = rows("wall-pulls.csv")
for pull in ["main", "oblique"]:
    for key in ["local_p90_mm", "connected_area_mm2"]:
        old, new = [median(float(r[key]) for r in wall
                           if r["pull"] == pull and r["release"] == v)
                    for v in ["7.2", "7.2.1"]]
        print(pull, key, round(100 * (new / old - 1), 2))
```

## Interpretation limits

The system uses partitioned mechanics. Whole-scene equivalence to a full-order solution has not been demonstrated. The V7.0 projection audit found a 95th-percentile jaw gap of about 1.6 pixels in each view, above the 0.5-pixel target. The geometric checks do not guarantee globally intersection-free motion. The tissue properties and the force responses are model assumptions awaiting independent experimental validation.

[Back to EndoForge](../../README.md)
