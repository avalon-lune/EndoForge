[EndoForge](README.md) / Contributing

# Contribute a reproducible result

Start with a small scientific question. A minimal example that shows a
visibility change, an incorrect unit conversion or a contact edge case helps
us reproduce the issue and decide what a fix must preserve.

## Before opening a pull request

1. Identify the study and the exact revision. For a bug report include the
   operating system, Python and NumPy versions, the command, the expected
   result and the observed result with units.
2. Keep the two numerical packages independent. The measurement example needs
   only the Python standard library. Use SI units or document the conversion
   at the boundary. State the coordinate system and sample origin.
3. For a method change include a numerical check and a failure case.
   Validate against an independent reference where possible. Explain any
   revised tolerances and how you obtained the reference values.
4. Include only synthetic examples or material cleared for public use.
   Document origin, transformations, permissions and attribution. Do not
   attach patient data, third-party clinical footage, machine-specific paths,
   private project files, secrets or third-party runtimes.
5. Write code, plots, instructions and submissions in English. Include alt
   text and numerical labels with units for figures. Preserve original research
   snapshots and avoid renaming published import paths.

## Local checks

Run from the repository root in a virtual environment with Python 3.10 or newer.

```sh
python -m pip install -r colon/requirements.txt -r endoluminal/requirements.txt
python -S -m endoluminal.verify
python -S -m endoluminal.measurement
python -m unittest discover -s colon/tests -v
python -m unittest discover -s endoluminal/tests -v
python -m colon.validation.evidence
python -m endoluminal.examples.replay_contact
python -m endoluminal.examples.compression
```

Changes to a numerical fixture need a documented source and new SHA-256
entries. Explain the change before updating expected results. For the legacy
trainer, hydrate Git LFS assets before running `python Phase11/verify_snapshot.py`.

## Propose a study

Provide the question, computational method, a small runnable example, a
test, a reference result with units and error tolerance, and a clear account
of what the public code can reproduce. For image sequences, define frame
numbering, time, camera transforms, clipping, depth and occlusion. For a
visual contribution, check keyboard access, both color schemes, small
viewports and image alternatives.

[Exterior development guide](colon/CONTRIBUTING.md) · [Viewer build](site/README.md) · [Terms](RIGHTS.md)
