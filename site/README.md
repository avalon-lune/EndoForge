[EndoForge](../README.md) / [Open the interactive study](https://avalon-lune.github.io/EndoForge/)

# Research viewer

The static viewer plays both research films and links the endoluminal image
sequence to material motion, first-surface depth and normal load per jaw.
All measurements come from synthetic geometry. The viewer uses HTML, CSS
and JavaScript, with no third-party scripts, tracking or remote fonts.

## Build locally

Use Python 3.10 or later from the repository root. Select a new output directory.
The build checks the local sources, downloads the stereo MP4 from the named
GitHub release, verifies its SHA-256 digest and copies only the listed files.

```sh
python site/build.py --check
python site/build.py --output ../endoforge-viewer
python -m http.server 8080 --bind 127.0.0.1 --directory ../endoforge-viewer
```

Open `http://127.0.0.1:8080/` in a browser. To build without a network connection,
add `--film PATH` to the build command and supply the
[original stereo film](https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-endoluminal-stereo.mp4). The two films and all site data
are served from the same output directory. The repository itself never needs to
be served as a website.

## Check the figures

| Link | Observation |
|---|---|
| [Point and pixel](https://avalon-lune.github.io/EndoForge/#track) | Select frames 51 and 52 or move either graph. The left pixel switches from the mucosa to the gripping pad. The green marker stays on material point 78778. |
| [Two eyes](https://avalon-lune.github.io/EndoForge/#stereo) | Compare 41 and 42 for point 84100. Each eye uses a different horizontal crop. A dashed ring denotes a hidden point. |
| [Recorded states](../endoluminal/notes/contact.md) | Compare the two jaw loads at 23 and 95 to the independent contact replay. |

The tracking panel has a separate playback clock from the two films.
Select a chart and use the arrow keys, Home, End or Space. The stereo panel
compares selected exposures independently. The comparisons use lossless
crops from the original left and right images. Neither interaction needs
the films. Browsers that signal a data-saving preference show static
figures first, with controls to request the interactive images.
Direct links to both movies remain available without JavaScript.

## Data layout

`data/sequence.json` contains 96 rows per series. Each array index is a
zero-based exposure at 30 Hz. Axial depths are in millimetres.

- `TR` holds point 78778 left u, v in pixels and Z, the fixed pixel's Z
  and first object ID, then point 84100 Z and its left first object ID.
- `JR` holds the site count and normal load in mN for jaw 203 followed by
  the same values for 204. Each value sums recorded contacts in one exposure.
- `pairs` contains the left and right views of point 84100. Each holds u, v,
  the point Z, the first object ID and first-surface Z.
- `images/pair-{k}.webp` at frames 23, 41, 42, 72 and 95 contains two
  380 × 220 crops side by side. Their origins are (950, 473) and
  (654, 473) in their respective 1920 × 1080 images. The film poster
  uses a separate, reduced overview at frame 0.
- `data/crops.json` holds 96 base64 WebP crops, 512 × 342 pixels from the
  left image with origin (878, 419). The yellow marker uses the center of
  pixel (1160, 584). The green marker uses a continuous projection.

The [measurement protocol](../endoluminal/notes/protocol.md) explains
visibility and sampling. [Component terms](../RIGHTS.md) distinguish the
source code, recordings and inputs.

## Publishing

After the release assets are public, maintainers can run
[Publish research viewer](../.github/workflows/pages.yml) from `main`.
The build verifies the film and assembles the files in a separate directory.
The deployment job alone receives permission to publish to GitHub Pages.
Pull requests run the local checks without publishing.
