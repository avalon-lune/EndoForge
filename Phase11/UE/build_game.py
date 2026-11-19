"""Build the teacher Win64 Game and bind its executable to the actual UE project inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from datetime import datetime, timezone

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "Prototype/LapTrainer"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def project_inputs():
    paths = [PROJECT / "LapTrainer.uproject"]
    for name in ("Source", "Config", "Content", "Scripts"):
        paths.extend(x for x in (PROJECT / name).rglob("*") if x.is_file())
    return {x.relative_to(PROJECT).as_posix(): digest(x) for x in sorted(paths)}


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--run", required=True)
    p.add_argument("--engine", type=Path, default=Path("E:/UE_5.7"))
    args = p.parse_args()
    if not args.run.isalnum():
        p.error("Use an alphanumeric build ID")
    output = HERE / "Builds" / args.run
    output.mkdir(parents=True, exist_ok=False)
    before = project_inputs()
    started = datetime.now(timezone.utc).isoformat()
    command = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
               str(PROJECT / "Scripts/Build.ps1"), "-EngineRoot", str(args.engine), "-Target", "Game"]
    with (output / "build.log").open("xb") as stream:
        rc = subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT).returncode
    binary = PROJECT / "Binaries/Win64/LapTrainer.exe"
    passed = rc == 0 and binary.is_file() and project_inputs() == before
    report = {"phase": 11, "project": str(PROJECT), "engine": str(args.engine),
              "command": command, "started_utc": started, "finished_utc": datetime.now(timezone.utc).isoformat(),
              "source_files_sha256": before, "passed": passed, "return_code": rc,
              "executable": str(binary), "executable_sha256": digest(binary) if passed else None,
              "log_sha256": digest(output / "build.log")}
    (output / "receipt.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(passed, binary, report["executable_sha256"])
    raise SystemExit(0 if passed else 1)
