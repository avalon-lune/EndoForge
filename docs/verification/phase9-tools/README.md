# Phase 9 historical review tools

These 16 scripts document the local Phase 9 engineering review sealed on 2 November 2026. They sit outside the 533-file frozen build input inventory. The [engineering summary](../phase9-summary.json) and [source identity inventory](../phase9-source-assets.json) describe the tested build.

## Which hashes apply

The [original manifest](manifest.json) records the workspace paths, publication paths, byte counts and SHA-256 hashes at the time of the review. Those historical identities remain unchanged. The [current checksums](published.sha256) identify the copies in this checkout, with paths relative to the repository root. Run `sha256sum -c docs/verification/phase9-tools/published.sha256` from that root to check them.

Eight public copies differ from the historical manifest.

- `create_packaged_gallery02.py` supplies the English package label for the review gallery.
- `run_presented_geometry_audits.py`, `delivery-preflight01/run_package_audits.py` and `native-geometry-final02/run_batch_final_eight_workers.py` use the current Python interpreter by default. Select a Python environment with the audit dependencies, including NumPy and Pillow. The first two runners also accept `--python`.
- `endurance-geometry-final02/write_endurance_index.py` retains the historical job metadata with interpreter basenames only. The initial liver audit failed because its interpreter lacked NumPy. The corrected run used a different interpreter.
- `finalize_build01.ps1`, `finalize_candidate_and_archive01.ps1` and `finalize_fresh_runtime01.ps1` resolve the workspace from the restored script location and default to `python` on the search path. Override the interpreter with `-PythonExe`. Use `-Root` for the build recipe or `-Workspace` for either other recipe to specify the project directory explicitly.

Local Git attributes preserve each script's line endings. For a byte-for-byte audit of the original review, use the archived versions matching `manifest.json`.

## Reuse the recipes

Restore the helpers to the original relative paths in the manifest. Several scripts depend on that directory depth. Execution also needs matching local evidence under `tmp/phase9` and `output/Phase9`, installed tools and fresh directories for new results. Keep new runs separate from preserved evidence.

Raw state traces, SDKs, compiled runtimes, delivery archives, reference documents and private media are excluded. Recorded results apply only to the tested local binaries. The public recipes establish no fresh build, new test results, human visual approval or clinical validation.
