# Vertex streams and a portable mesh

[streams.py](streams.py) converts a mechanical surface and a [film frame](../optics/README.md) into per-vertex data for a procedural mesh. It also models tangent quantization on the CPU so the optical normals can be checked before engine integration. [gltf.py](gltf.py) writes a self-contained mesh that can be viewed independently.

## Export a solved fold

```bash
python -m colon.examples.fold --output fold.gltf
```

The file must be new. It embeds the buffers and uses right-handed, Y-up coordinates in meters. The top surface carries wet normals, linear RGB vertex colors and three custom attributes. `_FILM_UM` holds the unquantized height in micrometers, `_SQUEEZE` holds the dimensionless response and `_MECHANICAL_NORMAL` stores the original geometric normal. Color varies with height and squeeze for inspection. The optional lower surface and boundary walls close this example. Standard viewers may ignore custom attributes.

## Prepare channels for an engine bridge

```python
import numpy as np
from colon.examples.fold import specimen
from colon.optics.film import SurfaceFilm
from colon.unreal.streams import VertexStreams, encode_frame, mesh_channels

section, grid, _, _ = specimen()
x = section.mid_mm
tangent = np.gradient(x[grid], axis=1).reshape(-1, 3)
film = SurfaceFilm(x, section.faces)
frame = film.advance(x, 0)
encoded = encode_frame(x, frame, tangent, sign=1)
motion, coating, base = encoded.blocks()
records = VertexStreams.read(motion, coating, base, engine_sign=encoded.tangent_sign)
mesh = mesh_channels(records)
wet, dry = mesh.reconstruct()
roughness = mesh.roughness(gloss=0.2)
```

Pass one tangent per material vertex in the same right-handed XYZ coordinates as the input mesh. The sign specifies whether the bitangent is `cross(normal, tangent)` or its negative. The encoder projects the tangent onto the wet tangent plane, swaps X and Y, scales millimeters to centimeters and reverses the tangent sign for the reflected basis. Keep the engine signs in the static mesh. Each call returns three headerless blocks for one frame. Concatenate like blocks in time order if an application uses separate streams.

| Block | Bytes per vertex | Layout |
|---|---:|---|
| motion | 36 | Three consecutive arrays of float32 triples, little-endian. Positions in cm, wet normals, then wet tangents. |
| film | 2 | Interleaved unsigned bytes. Height divided by 100 µm and capped at 1, followed by squeeze. Multiply both by 255 and round to nearest even. |
| base | 4 | Two little-endian signed int16 values. Project the mechanical normal onto the wet tangent and the unflipped cross product of wet normal and tangent. Multiply by 524272 and round to nearest even. |

The host supplies static indices, colors, UV0 and tangent signs. Keep correspondence across frames, account for the coordinate reflection when selecting winding and submit `position_cm`, `normal`, `tangent`, `tangent_sign` and `uv1` through `uv3` from `MeshChannels`. UV1 contains normalized height and squeeze. UV2 and UV3 are half-precision tangent-plane corrections for the coat and substrate. The first component of UV2 includes a 1/64 marker.

For the signed eight-bit tangent frame `X, Y, Z` used by this adapter, reconstruct a target as `normalize(Z + uX + vY)`. Subtract the marker from UV2 before applying this expression. A renderer retaining floating-point normals can use the original normals directly. The CPU `roughness` method evaluates the neutral-swatch clear-coat transfer.

## Technical origin and limits

The numerical conventions derive from the EndoForge research components `Source/LookV40/film_export.py`, `Source/Optics70/precision.py` and the optical vertex contract of `WholeColonScene.cpp`. These independent Python routines include no engine source, binaries, assets or material graphs. Tests cover binary layout, handedness, numerical reconstruction and glTF buffers. The error metrics concern vertex normals under neutral normal maps. They provide no evidence about pixel interpolation, GPU output, stereo path tracing or a deployed Unreal Engine project.
