[EndoForge](../README.md) / Contributing

# Contributing to the numerical studies

A useful change states which physical quantity it changes and how to test it.
Keep geometry, mechanics, measurement and appearance separate so that a visual
change can be checked against a numerical one.

1. Set up a clean environment as described in the [lab guide](README.md).
2. Add a small generated specimen or an analytic result that exposes the issue.
3. Run `python -m unittest discover -s colon/tests -v` from the repository root.
4. If the normal contact update changes, repeat the [two-site comparison](native/README.md).
5. Describe the units, boundary conditions, convergence tolerance and observable
   difference. List the Python and NumPy versions.

Keep discussion and public code comments in English. Use a separate branch.
Include only code and illustrations you have authority to contribute. Do not
submit confidential imagery, personal identifiers, local machine paths,
downloaded SDKs or credentials. Keep generated meshes and executables outside
the tracked tree. See [rights and dependencies](THIRD_PARTY.md) for the scope
of the code license.

## Reporting a numerical issue

Include the command, input dimensions, expected invariant, observed residual
and the smallest reproducible example. State whether you changed a motion
path, a material law or the measurement definition. A larger displacement
can follow any of these changes.

## Reviewing changes

- Check that rigid transformations do not create local strain and separated
  contacts carry no tensile normal force.
- Exercise at least one failure case. A solver that does not converge should
  report the failure.
- Compare forces, positions and energies in their own units. Declare a tolerance
  before examining results.
- Keep the earlier project and its verification records reproducible. Document
  a changed measurement in a separate revision instead of rewriting previous results.
