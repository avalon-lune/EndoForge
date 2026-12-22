[EndoForge](README.md) / Source, data and attribution

# What you can use

The project combines open numerical software, synthetic experiments, rendered
research figures and an earlier simulation trainer. Each component keeps its
own terms.

| Component | Scope |
|---|---|
| Exterior numerical software | Python and C++ files in [colon](colon/THIRD_PARTY.md) bearing the Apache-2.0 SPDX identifier use the [Apache License 2.0](colon/Apache-2.0.txt). |
| Endoluminal numerical software | Independently written Python files in [endoluminal](endoluminal/README.md) bearing the Apache-2.0 SPDX identifier use the [Apache License 2.0](endoluminal/Apache-2.0.txt). This includes the two-frame reader, tests and example drivers. |
| Endoluminal numerical inputs | The small synthetic tables in `endoluminal/fixtures/` and the two-exposure research extract may be downloaded, inspected and processed locally to run, check and report the experiments. Credit EndoForge and identify the release or commit. No additional redistribution license for these data is granted here. |
| Figures, text, films, recorded measurements, design and other assets | Their respective owners retain the rights. Public display does not grant a separate asset license. The data permission above applies only to the specified endoluminal numerical inputs. |
| Earlier trainer and external components | The [original component inventory](docs/THIRD_PARTY.md), source notices and upstream terms continue to apply. |

The [viewer](site/README.md) plots selected output from the two studies. The
interactive endoluminal time traces derive from the same synthetic pull as
the stereo film. Values in the media and interactive traces remain research
measurements. The marked Python, CSS and JavaScript sources of the viewer use the
[Apache License 2.0](endoluminal/Apache-2.0.txt). The grant covers only marked sources.

## Provenance

Avalon publishes the marked numerical implementations under the terms above.
The exterior and endoluminal studies use synthetic geometry. They share a
parent colon model and have different targets, tissue representations, instruments
and cameras. The endoluminal material tables describe a numerical specimen.
The contact samples and projections derive from one simulated interaction.
The accompanying images depict simulations. No patient footage or clinical
records enter these research examples.

The reference simulation used a native solver, Blender, Mitsuba 3, Dr.Jit and
GPU acceleration. The open numerical experiments use Python and, where indicated,
NumPy. Install dependencies separately under their own terms. No engine,
third-party runtime, source anatomy archive or complete production workspace is
included in these examples.

For attribution, use [CITATION.cff](CITATION.cff) and the exact code revision.
For other uses of a data or media asset, contact the maintainer before
redistributing it.
