# EndoForge Phase 11 — Source and build

This is the source of the three-mode gallbladder trainer. Each mode uses the same wall, instruments, liver-bed attachments and camera. The local Win64 demonstration runs of 19 November 2026 identify the current HYBRID executable, game executable and anatomy by SHA-256. [Technical guide](../docs/PHASE11.md) · [Build identity](../docs/verification/phase11/identity.json) · [Measurements](../docs/verification/phase11/README.md)

| Part | Source and purpose |
|---|---|
| Mechanical model | [Original editable Blender anatomy, meshes and tissue description](../Assets/Phase9) · [Authoring scripts](../Scripts/BlenderPhase9) |
| HYBRID | [Native C++ solver](Solver/Physics), [component checks](Solver/Tests) and [independent corotated numerical reference](Solver/Reference) |
| FEM and XPBD | [Separate control executable source](Controls/Physics), with solver selection at launch |
| Unreal Engine | [Editable UE project](UE/Prototype/LapTrainer/LapTrainer.uproject), [game module](UE/Prototype/LapTrainer/Source/LapTrainer) and [build receipt generator](UE/build_game.py) |
| Win64 startup | [Launcher and process policy](Runtime) coordinate the game and selected native process and verify the executable and mesh digests |
| Source verification | [Snapshot verifier](verify_snapshot.py) checks the published inputs, measurement tables and six original screenshots |

## Operate the matching demonstration build

In the assembled Win64 demonstration directory, run `StartTrainer.cmd`. Choose **H** for the hybrid, **F** for FEM or **X** for XPBD. Press **C** to change the active grasper, **F** to latch or open its jaws, or hold **Space** to stay closed. **T / G** advance and retract along the shaft. Use **H** inside the game for help and **F10** to end the session and return to solver selection. Changing the solver starts a fresh session. [Interaction code](UE/Prototype/LapTrainer/Source/LapTrainer/TrainingScene.cpp) · [Example poses](../docs/images/phase11/README.md)

The launcher expects `Physics/LapPhysics.exe` for the controls, `PhysicsHybrid/LapPhysics.exe` for HYBRID, the cooked UE runtime, the anatomy and `phase11-build-receipt.json` together. It checks the native binary, game binary and mesh before starting. The compiled demonstration and licensed third-party runtime libraries are distributed separately. The hash record identifies the tested build for anyone evaluating a separately supplied copy.

## Build the native projects

Use Windows x64, Visual Studio 2022 with the C++ workload, CMake, Python 3.11 or newer for the verification scripts, and Git LFS for Unreal assets. The native projects use the SOFA 26.06.00 SDK, Eigen 3.4.0, Boost 1.87.0 and JSON headers. The shared dependency script provisions the pinned dependencies under `ThirdParty`. Run the following from the repository root. [Pinned versions and checksums](Controls/Physics/dependencies.json) · [Dependency script](../Physics/download-dependencies.ps1)

```powershell
git lfs pull
python -B Phase11/verify_snapshot.py
& .\Physics\download-dependencies.ps1

$dependencies = (Resolve-Path ThirdParty).Path
$toolsDir = Join-Path $dependencies 'physics-tools'
$binDir = Join-Path $toolsDir 'cmake-4.4.4-windows-x86_64/bin'
$cmakeExe = Join-Path $binDir 'cmake.exe'
$ctestExe = Join-Path $binDir 'ctest.exe'
$sdkDir = Join-Path $dependencies 'SOFA/sdk/SOFA_v26.06.00_Win64'
$options = @('-G','Visual Studio 17 2022','-A','x64',
  "-DSOFA_ROOT=$sdkDir", "-DPHYSICS_TOOLS_INCLUDE=$toolsDir",
  "-DEIGEN3_INCLUDE_DIR=$toolsDir/eigen-3.4.0", "-DBOOST_ROOT=$toolsDir/boost_1_87_0")
& $cmakeExe -S Phase11/Solver/Physics -B build/phase11-hybrid @options
& $cmakeExe --build build/phase11-hybrid --config Release --target LapPhysics Phase6ToolCollisionTests PackedMaterialEquivalence TractionRollbackTests TravelClockChecks
& $ctestExe --test-dir build/phase11-hybrid -C Release --output-on-failure

& $cmakeExe -S Phase11/Controls/Physics -B build/phase11-controls @options
& $cmakeExe --build build/phase11-controls --config Release --target LapPhysics
```

The native executables are emitted into each source tree's `Physics/runtime` directory. The included [original build script](Solver/Scripts/BuildPhase11Physics.ps1) can also assemble the hybrid side against a supplied `-ThirdPartyRoot` and a compatible `-RuntimeBaseline` directory of runtime libraries. The commands above explicitly set the dependency paths. The four named hybrid component checks passed on a fresh build of the published sources. Their coverage includes tool collision, packed material equivalence, rollback and first-close travel integration.

## Check the controls and the numerical reference

The controls register three CTest targets. A separate reference build checks analytic forces, rigid rotation, finite-difference tangents and coupled contact. These three targets and the reference test passed on the published checkout in addition to the four hybrid checks. The standalone reference-test recipe includes the packed-material implementation and its Windows compile flags.

```powershell
& $cmakeExe --build build/phase11-controls --config Release --target Phase6ToolCollisionTests Phase10ElasticTests Phase10DualTests
& $ctestExe --test-dir build/phase11-controls -C Release --output-on-failure

& $cmakeExe -S Phase11/Solver/Reference -B build/phase11-reference -G 'Visual Studio 17 2022' -A x64 "-DEIGEN3_INCLUDE_DIR=$toolsDir/eigen-3.4.0"
& $cmakeExe --build build/phase11-reference --config Release
& $ctestExe --test-dir build/phase11-reference -C Release --output-on-failure
```

## Build Unreal and inspect the package identity

Use UE 5.7.4 and a short checkout path on Windows. Replace the example engine path below. Every run needs a fresh alphanumeric label. The build script records hashes of all UE project inputs before and after building the Development Game. The local build receipt records the executable that this particular build produced. Cooking content and assembling matching native runtime libraries are additional steps for a runnable package.

```powershell
python -B Phase11/UE/build_game.py --run LocalBuild01 --engine E:/UE_5.7
```

The [public identity record](../docs/verification/phase11/identity.json) covers the measured game, both native binaries, the anatomy and the published source files. A new compilation has its own executable identity. Numerical and window measurements in this repository belong to the binaries identified in that record. [Technical guide](../docs/PHASE11.md) · [Evidence and definitions](../docs/verification/phase11/README.md)
