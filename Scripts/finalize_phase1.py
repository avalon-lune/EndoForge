"""Collect existing verification evidence, hash the deliverable and create its ZIP."""
from pathlib import Path
from datetime import datetime
import hashlib
import json
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / 'output/Phase1/LapTrainer'
EVIDENCE = ROOT / 'output/verification'
VERIFY = PACKAGE / 'Verification'


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def main():
    physics = read_json(ROOT / 'Physics/runtime/physics-test-results.json')
    network = read_json(ROOT / 'Physics/runtime/network-test-results.json')
    keyboard = read_json(EVIDENCE / 'packaged-key-input/key-input-test.json')
    auto_log = (EVIDENCE / 'packaged-integration/trainer.log').read_text(encoding='utf-8-sig')
    assert physics['passed'] and network['passed'] and keyboard['passed'], 'A regression report failed'
    assert 'LAP_AUTODEMO complete. Requesting exit.' in auto_log
    assert '02_grasp.png grasp=1' in auto_log and '04_release.png grasp=0' in auto_log
    assert 'BUILD SUCCESSFUL' in (ROOT / 'Prototype/LapTrainer/Saved/Logs/Package-final.log').read_text(encoding='utf-8-sig')
    screenshots = [EVIDENCE / 'packaged-integration' / name for name in
                   ('01_initial.png', '02_grasp.png', '03_traction.png', '04_release.png', '05_reset.png')]
    screenshots.append(EVIDENCE / 'packaged-key-input/06_key_input_overview.png')
    assert all(p.is_file() and p.stat().st_size > 10000 for p in screenshots)
    VERIFY.mkdir(parents=True, exist_ok=True)
    for path in screenshots:
        shutil.copy2(path, VERIFY / path.name)
    for path in (ROOT / 'Physics/runtime/physics-test-results.json',
                 ROOT / 'Physics/runtime/network-test-results.json',
                 EVIDENCE / 'packaged-key-input/key-input-test.json'):
        shutil.copy2(path, VERIFY / path.name)
    shutil.copy2(EVIDENCE / 'packaged-integration/trainer.log', VERIFY / 'packaged-auto-demo.log')
    shutil.copy2(EVIDENCE / 'packaged-key-input/trainer.log', VERIFY / 'packaged-key-input.log')
    summary = {
        'assembled_at': datetime.now().astimezone().isoformat(),
        'engine': 'Unreal Engine 5.7.4', 'physics': 'SOFA 26.06.00',
        'platform': 'Windows x64, DirectX 11, Development build',
        'physics_regression_passed': physics['passed'],
        'network_regression_passed': network['passed'],
        'packaged_keyboard_integration_passed': keyboard['passed'],
        'packaged_visual_sequence_completed': True,
        'screenshots': [p.name for p in screenshots],
        'physics_exe_sha256': sha256(PACKAGE / 'Physics/LapPhysics.exe'),
        'game_exe_sha256': sha256(PACKAGE / 'LapTrainer/Binaries/Win64/LapTrainer.exe'),
        'limitations': [
            'Uncalibrated material and force values; no clinical validation.',
            'Near-field compliant grasp; no complete jaw-surface friction/contact solver.',
            'Gravity disabled; fixed tissue edge; no cutting, suturing or haptics.',
            'Automated keyboard integration is not a physical mouse hardware test.',
            'The visual sequence was captured before the final keyboard-test-only code addition.'
        ]
    }
    (VERIFY / 'verification-summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding='utf-8')
    report = f'''# Phase 1 verification record

The standalone UE 5.7.4 Windows package ran successfully on this computer. Start it with `StartTrainer.cmd` in the package root.

| Check | Result and evidence |
|---|---|
| UE compilation and Windows packaging | Succeeded. See `verification-summary.json` for the final game executable's SHA-256. |
| SOFA numerical regression | Passed at rest, on grasp, traction, release and reset, during repeated extreme motions and on release beyond the travel limit. |
| Local TCP protocol | Passed malformed message rejection, timeout release, reconnection, 10 resets and disconnection on oversized messages. |
| Standalone path and captures | Completed. Images 01–05 show the initial state, grasp, traction, release and reset in order. |
| Final packaged keyboard input | Passed. `S` lowers the tool, `Space` grasps, `W` lifts, releasing `Space` lets go, `R` resets and `Tab` changes the view. |

The keyboard test injects `InputKey` events through the PlayerController. The normal interaction code reads them without directly setting the tip position. The tip reached a minimum height of {keyboard['min_tip_height_cm']:.3f} cm and a maximum held height of {keyboard['max_held_tip_height_cm']:.3f} cm. Peak model reaction was {keyboard['peak_force_n']:.3f} N. These values check responsiveness only.

The SOFA mesh has {physics['node_count']} nodes, {physics['tetrahedron_count']} tetrahedra and {physics['surface_triangle_count']} surface triangles. Numerical regression solve time was {physics['step_p95_ms']:.2f} ms at the 95th percentile and {physics['step_max_ms']:.2f} ms at maximum. These timings apply only to this run on this computer.

## Manual test

1. Double-click `StartTrainer.cmd` and wait for `PHYSICS CONNECTED`.
2. Press `S` or scroll down to lower the tip from 22 mm to the tissue surface at about 12 mm.
3. Hold `Space` to grasp and press `W` to lift. Release `Space` and watch the recoil.
4. Right-drag to move the tip. Use `Q` / `E` to rotate, `Tab` to change views, `R` to reset and `F10` to exit.

Mouse feel and clinician feedback require hands-on testing. The automated checks cannot establish medical validity.

## Scope

SOFA solves a corotational tetrahedral finite element model. A compliant constraint captures tissue within 8 mm of the tip and releases it beyond 35 mm of traction. Gravity is off, the rear edge is fixed and the material is uncalibrated. Full frictional jaw collision, cutting, suturing and force feedback remain outside scope.

Images 01–05 came from the packaged build before the keyboard test was added. The final build added only the separate test entry point and retained the same materials, scene and solver. Image 06 and `key-input-test.json` come from the final package. The JSON files record all checks and hashes. This directory also contains the game test logs.
'''
    (VERIFY / 'verification-record.md').write_text(report, encoding='utf-8')
    files = []
    for path in sorted(PACKAGE.rglob('*')):
        if not path.is_file():
            continue
        rel = path.relative_to(PACKAGE)
        if rel.name == 'package-manifest.json' or rel.suffix.lower() == '.pdb':
            continue
        if rel.parts[0] == 'Logs' or rel.parts[:2] == ('LapTrainer', 'Saved'):
            continue
        files.append(path)
    manifest = [{'path': p.relative_to(PACKAGE).as_posix(), 'bytes': p.stat().st_size, 'sha256': sha256(p)} for p in files]
    manifest_path = PACKAGE / 'package-manifest.json'
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    files.append(manifest_path)
    zip_path = PACKAGE.parent / 'LapTrainer_Phase1_Win64.zip'
    with zipfile.ZipFile(zip_path, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=5, allowZip64=True) as archive:
        for path in files:
            archive.write(path, 'LapTrainer/' + path.relative_to(PACKAGE).as_posix())
    with zipfile.ZipFile(zip_path) as archive:
        bad = archive.testzip()
        assert bad is None, f'ZIP CRC failure: {bad}'
    digest = sha256(zip_path)
    (zip_path.parent / (zip_path.name + '.sha256')).write_text(f'{digest}  {zip_path.name}\n', encoding='ascii')
    print(json.dumps({'zip': str(zip_path), 'files': len(files), 'uncompressed_bytes': sum(p.stat().st_size for p in files),
                      'zip_bytes': zip_path.stat().st_size, 'sha256': digest, 'zip_crc_passed': True}, indent=2))


if __name__ == '__main__':
    main()
