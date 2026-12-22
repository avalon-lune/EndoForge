# SPDX-License-Identifier: Apache-2.0
"""Check all shipped numerical fixtures before using them as a reference."""
from __future__ import annotations

import hashlib
from pathlib import Path
import re
import sys

FIXTURES = Path(__file__).resolve().parent / "fixtures"
ENTRY = re.compile(r"([a-f0-9]{64})  ([a-zA-Z0-9_.-]+(?:/[a-zA-Z0-9_.-]+)*)")


def check_files(folder: Path = FIXTURES) -> int:
    """Reject duplicates, aliases, omitted data, links and out-of-tree paths."""
    folder = Path(folder)
    manifest = folder / "SHA256SUMS"
    if folder.is_symlink() or manifest.is_symlink():
        raise ValueError("A fixture root or manifest cannot be a symbolic link")
    wanted = {}
    for line in manifest.read_text(encoding="ascii").splitlines():
        entry = ENTRY.fullmatch(line)
        if entry is None:
            raise ValueError("Expected a SHA-256 digest and a relative file name")
        digest, name = entry.groups()
        if (name in wanted or name == "SHA256SUMS"
                or any(part in (".", "..") for part in name.split("/"))):
            raise ValueError(f"Invalid or duplicate fixture name: {name}")
        wanted[name] = digest
    if not wanted:
        raise ValueError("The fixture manifest is empty")
    present = set()
    for path in folder.rglob("*"):
        if path.is_symlink() or not path.resolve().is_relative_to(folder.resolve()):
            raise ValueError("An unexpected link occurs in the fixtures")
        if path.is_file() and path != manifest:
            present.add(path.relative_to(folder).as_posix())
    if present != set(wanted):
        raise ValueError(f"Unexpected or missing fixture files: {sorted(present ^ set(wanted))}")
    for name, expected in wanted.items():
        if hashlib.sha256((folder / name).read_bytes()).hexdigest() != expected:
            raise ValueError(f"SHA-256 mismatch: {name}")
    return len(wanted)


def main() -> int:
    try:
        count = check_files()
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    print(f"Verified {count} numerical fixtures (SHA-256).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
