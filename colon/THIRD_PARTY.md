[EndoForge](../README.md) / Rights and provenance

# Rights for the colon studies

## Code covered by Apache-2.0

Avalon licenses the independently written numerical source files that carry the
`SPDX-License-Identifier: Apache-2.0` line under the [Apache License, Version 2.0](Apache-2.0.txt).
The scope is the marked Python and C++ source in this directory and its
subdirectories, including numerical tests and example drivers. The license
does not extend to other files merely because they share a directory.

## Material with rights reserved

The text, artwork, figures, films, animation, example traces, measurement
tables and section coordinates retain their respective rights. No additional
redistribution license is granted for those items. The same applies to the
earlier project outside this directory, including its original Unreal assets.
See the earlier [component inventory](https://github.com/avalon-lune/EndoForge/blob/e2108f0bc7f4aa88df417770428cc62bf32026d4/docs/THIRD_PARTY.md).

The films were assembled from rendered simulation frames. The same synthetic
geometry and model records inform the illustrations. Section contours are
derived from triangle intersections in instrument coordinates. All time labels
in the figures refer to original simulation time. Model geometry, load values
and material parameters are computational constructs. No patient video,
hospital records, annotated reference footage or external anatomical atlas is
included in these studies.

## Dependencies and tools

| Component | Role | Distribution |
|---|---|---|
| [Python](https://docs.python.org/3/license.html) | Numerical examples and validation | Install separately |
| [NumPy](https://numpy.org/doc/stable/license.html) | Array operations, FFTs and small dense linear solves | Install separately from the requirements file |
| Standard C++20 toolchain | Optional two-site contact oracle | Supply your own compiler and standard library |
| [glTF 2.0](https://www.khronos.org/gltf/) | Interchange format for the generated specimen | The writer uses the Python standard library and NumPy |

The full-scene research pipeline used Blender, MSVC, Eigen, Embree, oneTBB,
Warp, CUDA and Unreal Engine with DirectX 12. These are described for
attribution. The numerical examples run without them. No engine sources,
SDKs, compiler binaries, proprietary runtime, anatomical source mesh or
third-party font files accompany the colon studies.

The [source guide](notes/implementation.md) distinguishes algorithms implemented
here from the full-scene implementation that produced the films. No license
is granted here to the latter implementation.
