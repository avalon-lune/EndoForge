"""Check a hydrated Phase 11 source checkout and its published measurements."""
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EVIDENCE = ROOT / "docs/verification/phase11"
GALLERY = ROOT / "docs/images/phase11"


def read_json(path):
    return json.loads(path.read_bytes())


def main():
    identity = read_json(EVIDENCE / "identity.json")
    measurements = read_json(EVIDENCE / "measurement-provenance.json")
    gallery = read_json(GALLERY / "provenance.json")
    entries = {ROOT / name: sha for name, sha in identity["source_and_assets_sha256"].items()}
    entries.update({ROOT / name: sha for name, sha in identity["publication_build_files_sha256"].items()})
    entries.update({EVIDENCE / name: sha for name, sha in measurements["published_tables_sha256"].items()})
    entries.update({GALLERY / shot["file"]: shot["sha256"] for shot in gallery["images"]})

    failures = 0
    for path, expected in entries.items():
        if path.is_file():
            with path.open("rb") as source:
                actual = hashlib.file_digest(source, "sha256").hexdigest()
            if actual == expected:
                continue
        failures += 1
        print(f"Missing or mismatched: {path.relative_to(ROOT)}", file=sys.stderr)
    if failures:
        print("Hydrate Unreal assets with git lfs pull and check the selected revision.", file=sys.stderr)
        return 1
    print(f"Verified {len(entries)} source, model, measurement and image files.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
