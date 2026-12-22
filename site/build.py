# SPDX-License-Identifier: Apache-2.0
"""Build the static research site from an explicit list of files, using Python 3.10+."""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import math
from pathlib import Path
import shutil
from urllib.request import Request, urlopen

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
STEREO = "https://github.com/avalon-lune/EndoForge/releases/download/research-2026.12/EndoForge-endoluminal-stereo.mp4"
STEREO_HASH = "f63449ca3eae261e3a8d4cc99281bf7a6d0ef90f43002e64d2b547a00ac59515"
EXTERIOR_HASH = "3f54dff5b4f19b6118651e04b808f4908510bf08bd5b2e7660287cc9d8f6bdc5"
DATA_HASH = "0a3291839553d0297b1a6b38c7e055caa851f57351b4524e7de43598ac1cd91c"
CROP_HASH = "ed6b2f9c7ee7239105a4a2a8abb333c4d2526098715da70d9d7c96dbc3a89075"
PAIR_HASHES = {
    "pair-23.webp": "fb9850d11a57f1544f5d08e2ee76ff594ccee5097cfd50d0edb6a030ec429a4c",
    "pair-41.webp": "6c40bc6977970265e6f3a4a039f65990732bd0170065b188b07bf705dd34a5a0",
    "pair-42.webp": "d2c65e86b15352d0798ccb322ad14dcac1a5d5b3f3d76f42f3521f93819ffcc5",
    "pair-72.webp": "73d5dee1536c6babcbd8e00260779d5c0b17629dad55c599ab25002db6f01477",
    "pair-95.webp": "df92c11439b977744274a57408f136e8bb2f7101b06519f89a58d5e6283c2367"
}
ASSETS = {
    target: HERE / target
    for target in (
        "index.html", "style.css", "study.js", "inside.vtt", "exterior.vtt",
        "data/crops.json", "data/sequence.json", "images/exterior.webp",
        "images/mark.svg", "images/share.jpg",
        "images/pair-0.webp", *(f"images/{name}" for name in PAIR_HASHES),
    )
}
ASSETS.update({
    "images/endoforge.jpg": PROJECT / "docs/studies/endoforge.jpg",
    "media/exterior.mp4": PROJECT / "colon/films/model-film.mp4",
    **{f"images/{key}.jpg": PROJECT / f"endoluminal/figures/{key}.jpg"
       for key in ("wall", "track", "stereo")},
})


def require(test, reason):
    if not test:
        raise ValueError(reason)


def verify(source: Path, expected: str):
    require(hashlib.sha256(source.read_bytes()).hexdigest() == expected,
            f"Digest mismatch for {source.name}")


def verify_assets():
    for name, source in ASSETS.items():
        require(source.resolve().is_relative_to(PROJECT) and not source.is_symlink()
                and source.is_file(), f"Invalid asset for {name}")
    for name, checksum in PAIR_HASHES.items():
        verify(ASSETS[f"images/{name}"], checksum)
    verify(ASSETS["media/exterior.mp4"], EXTERIOR_HASH)
    verify(ASSETS["data/sequence.json"], DATA_HASH)
    verify(ASSETS["data/crops.json"], CROP_HASH)
    rows = json.loads(ASSETS["data/sequence.json"].read_bytes())
    crops = json.loads(ASSETS["data/crops.json"].read_bytes())
    require(set(rows) == {"TR", "JR", "pairs"}, "Unexpected series")
    require(len(crops) == 96 and all(len(v) == 96 for v in rows.values()), "Frame count")
    for k in range(96):
        tr, jr, pair = (rows[key][k] for key in ("TR", "JR", "pairs"))
        require(len(tr) == 7 and len(jr) == 4 and len(pair) == 2
                and all(len(eye) == 5 for eye in pair), "Column count")
        require(all(math.isfinite(v) for v in tr + jr + pair[0] + pair[1]), "Nonfinite data")
        require(878 <= tr[0] < 1390 and 419 <= tr[1] < 761, "Track outside left crop")
        require(tr[4] == (110 if k < 52 else 203), "First-hit sequence")
        require(pair[0][3] == tr[6] == (203 if k < 42 else 110)
                and pair[1][3] == 110, "Eye identity or visibility")
        require(all(x > 0 for x in jr), "Nonpositive recorded contact")
        image = base64.b64decode(crops[k], validate=True)
        require(image[:4] == b"RIFF" and image[8:12] == b"WEBP", "Crop format")
    require(abs(rows["TR"][95][2] - rows["TR"][23][2] + 1.341916) < 1e-6, "Depth change")
    require([sum(rows["JR"][i][::2]) for i in (23, 95)] == [452, 408], "Loaded site counts")
    require(len({str(f.resolve()) for f in ASSETS.values()}) == len(ASSETS), "Duplicate source")


def build(output: Path, film: Path | None):
    verify_assets()
    if film:
        verify(film, STEREO_HASH)
        video = film.read_bytes()
    else:
        with urlopen(Request(STEREO, headers={"User-Agent": "EndoForge-site-builder"}), timeout=90) as conn:
            video = conn.read(8_381_242)
    require(len(video) == 8_381_241 and hashlib.sha256(video).hexdigest() == STEREO_HASH,
            "Unverified stereo film")
    output = output.resolve()
    output.mkdir(exist_ok=False, parents=True)
    for target, source in ASSETS.items():
        dest = output / target
        dest.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(source, dest)
    (output / "media/stereo.mp4").write_bytes(video)
    require(set(p.relative_to(output).as_posix() for p in output.rglob("*") if p.is_file())
            == set(ASSETS) | {"media/stereo.mp4"}, "Unexpected site content")
    print(f"Built {len(ASSETS) + 1} public files.")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    task = cli.add_mutually_exclusive_group(required=True)
    task.add_argument("--check", action="store_true", help="Verify the local inputs without a download")
    task.add_argument("--output", type=Path, help="A new directory to hold the standalone site")
    cli.add_argument("--film", type=Path, help="Local copy of the exact stereo release MP4")
    args = cli.parse_args()
    if args.check:
        verify_assets()
        if args.film:
            verify(args.film, STEREO_HASH)
        print("Verified source files and 96 synchronized observations.")
    else:
        build(args.output, args.film)


if __name__ == "__main__":
    main()
