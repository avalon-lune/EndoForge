[EndoForge](../README.md) / [Exterior colon](overview.md) / Numerical studies　 ·　 [Endoluminal experiments](../endoluminal/README.md)

# Run the tissue experiments

[Architecture](notes/architecture.md) · [Worked results](notes/lab.md) · [Adapt the analysis to another mesh](notes/porting.md)

These small numerical studies isolate mechanisms used in the exterior colon
model. The first measures relaxation under a probe. The second solves for a
lifted fold and writes a 3D mesh. A third command checks the published
measurements. All use generated geometry or the numerical tables in this tree.

## Set up

Run commands from the repository root. Use Python 3.10 or newer and NumPy 2.x.
The reference environment is CPython 3.12.16 with NumPy 2.3.5 on Windows x64.
The CPU examples generate their own specimens. If you already have the files,
start with the virtual environment below. For a new checkout, this selection
keeps the numerical modules, tests and measurement tables together while
leaving films, illustrations and engine assets out of your working tree.

```sh
git clone --filter=blob:none --sparse https://github.com/avalon-lune/EndoForge.git
cd EndoForge
git sparse-checkout set colon/examples colon/interactions colon/mechanics colon/model colon/native colon/notes colon/optics colon/tests colon/unreal colon/validation
```

Read the illustrated pages on GitHub or add the media directories with
`git sparse-checkout add colon/figures colon/films`. For a full checkout of
the earlier engine assets, install Git LFS first.

### Create an environment

```sh
python -m venv .venv
```

In PowerShell, activate the environment with `.venv\Scripts\Activate.ps1`.
In a POSIX shell, use `. .venv/bin/activate`. Then install the [numerical dependency](requirements.txt).

```sh
python -m pip install -r colon/requirements.txt
```

## 01 · Indent, hold and release

```sh
python -m colon.examples.indentation
python -m colon.examples.indentation --thickness 0.8 --hz 480 --csv thin.csv
```

The probe advances 1 mm, holds, then clears the surface. In the default
experiment the force falls from 0.081228 N to 0.064514 N during the hold.
At 0.75 s the probe exerts no load and the surface retains 0.085192 mm of
displacement. Compare the effect of reducing relative thickness while keeping
the probe motion fixed. The CSV contains the full history, including the
initial pose. [Contact model and units](mechanics/README.md) ·
[Reference samples](examples/indentation_reference.csv)

## 02 · Lift a fold and inspect both faces

```sh
python -m colon.examples.fold --output fold.gltf
```

Choose a new output filename each time. The exporter preserves existing files.
Open the resulting self-contained glTF in a compatible viewer. The example
uses 400 midsurface vertices and 720 triangles. A short strip at the root
stays fixed and the center of the free edge moves. Inspect the free-node
residual, reconstructed thickness, wall reactions, conservation of wet-film
volume and error in reconstructed normals. A successful solve has a maximum
free-node residual below 0.000001 N for this example.

[Shell mechanics](model/README.md) · [Wet surface](optics/README.md) ·
[Rendering adapter](unreal/README.md)

## 03 · Verify the calculations

```sh
python -m colon.validation.evidence
python -m unittest discover -s colon/tests -v
```

The first command needs only the standard library. It checks four tables and
the jaw sections and prints the figures used in the motion comparisons.
The second exercises numerical invariants and invalid inputs. For an independent
C++20 solution of the two-contact problem, see the
[native comparison](native/README.md).

Test sources cover [geometry](tests/test_geometry.py), [film and export](tests/test_geometry_optics.py), [mechanics](tests/test_mechanics.py), [interactions](tests/test_mechanics_interactions.py) and [motion measurement](tests/test_motion.py).

## What the two implementations share

The public numerical modules use the same physical quantities and selected
equations as the research scene. They make assumptions explicit so individual
mechanisms can be tested without the scene. The film was rendered with the
full anatomical assembly, native dynamics and a separate path tracer. These
examples do not recreate its exact meshes, trajectories or final images.

[Map of methods and source](notes/implementation.md) ·
[Motion measurements](validation/README.md) ·
[Contributing](CONTRIBUTING.md) · [Code license and other rights](THIRD_PARTY.md) ·
[Cite](CITATION.cff)
