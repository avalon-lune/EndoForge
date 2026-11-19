# Game04 source and build guide

This is the teacher-project Win64 build published locally on 18 November 2026. It offers FEM, XPBD and HYBRID on the same gallbladder. The public source snapshot was extracted from the verified Game04 ZIP. The 32 shared anatomy files in the existing repository matched the archive byte for byte. The full archive SHA-256 and per-file digests are in the [identity record](../docs/verification/phase11/identity.json).

| Directory | Purpose |
|---|---|
| [Solver](Solver) | The exact HYBRID C++ solver, independent numerical reference code, build script and two native checks. |
| [Controls](Controls) | Sources for the separate native executable used by the FEM and XPBD controls, including the three CMake material-test targets. |
| [UE/Prototype/LapTrainer](UE/Prototype/LapTrainer) | The exact UE project inputs used for Game04, including the game module, assets, configuration and authoring scripts. |
| [Runtime](Runtime) | The launch scripts from the assembled Win64 distribution. They look for the native DLLs, executables, cooked game and build receipt beside them in that distribution. |
| [Model](../Assets/Phase9) | The original editable anatomy, tetrahedral-wall inputs, liver collision surface and visual assets shared by the three methods. |
| [Measurements](../docs/verification/phase11) | Raw-precision tabulated measurements for the three native methods, reference refinement and actual UE window observations. |
| [Gallery](../docs/images/phase11/README.md) | Original UE images with their capture and build provenance. |

## Run the delivered Win64 build

Extract the local `EndoForge-Phase11-FEM-XPBD-HYBRID-Win64.zip` in full, then run `StartTrainer.cmd` in the extracted folder. Use **F** for FEM, **X** for XPBD, or **H** for HYBRID. The game identifies the connected solver in its HUD. Press **F10** to leave the session and return to the solver menu. The source repository follows the earlier milestones' distribution convention. Compiled UE, SOFA DLLs and the assembled Win64 ZIP are distributed separately.

## Build from repository sources

Use Windows x64, Visual Studio 2022 with the C++ workload, UE 5.7.4, CMake and the pinned SOFA 26.06.00 SDK, Eigen 3.4.0, Boost 1.87.0 and JSON headers. Hydrate the UE assets with Git LFS. From the repository root the shared [dependency installer](../Physics/download-dependencies.ps1) provisions the native dependencies under `ThirdParty`. [Dependency versions and checksums](Controls/Physics/dependencies.json)

```powershell
git lfs pull
& .\Physics\download-dependencies.ps1
$dependencies = (Resolve-Path ThirdParty).Path
$toolsDir = Join-Path $dependencies 'physics-tools'
$cmakeExe = Join-Path $toolsDir 'cmake-4.4.4-windows-x86_64/bin/cmake.exe'
$sdkDir = Join-Path $dependencies 'SOFA/sdk/SOFA_v26.06.00_Win64'
$options = @('-G','Visual Studio 17 2022','-A','x64',
  "-DSOFA_ROOT=$sdkDir", "-DPHYSICS_TOOLS_INCLUDE=$toolsDir",
  "-DEIGEN3_INCLUDE_DIR=$toolsDir/eigen-3.4.0", "-DBOOST_ROOT=$toolsDir/boost_1_87_0")
& $cmakeExe -S Phase11/Solver/Physics -B Phase11/Solver/Physics/build @options
& $cmakeExe --build Phase11/Solver/Physics/build --config Release --target LapPhysics
& $cmakeExe -S Phase11/Controls/Physics -B Phase11/Controls/Physics/build @options
& $cmakeExe --build Phase11/Controls/Physics/build --config Release --target LapPhysics
python -B Phase11/UE/build_game.py --run LocalBuild01 --engine E:/UE_5.7
```

Replace the example engine path with your UE installation and choose a fresh build label when rerunning. The two native executables go to their respective `Physics/runtime` directories. The UE build creates a development game binary and a local build receipt. Producing a distributable runtime also requires UE cooked content and the matching licensed SOFA runtime libraries. The source and the historical binaries have distinct identities; the numerical and window receipts describe the identified Game04 binaries. A clean-machine rebuild has not been independently qualified.

The [Chinese technical report](../docs/PHASE11.zh-CN.md) explains the hybrid step, weights, force definitions and results. Earlier phase development entry points remain under the repository root.
