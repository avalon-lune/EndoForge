param(
    [string]$ThirdPartyRoot,
    [string]$RuntimeBaseline = (Join-Path $PSScriptRoot '../../../../../../../output/Phase10/EndoForge-Phase10-FEM-XPBD-Win64/Physics')
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$native=Join-Path $root 'Physics'
if (!$ThirdPartyRoot) {
    $ThirdPartyRoot=Join-Path $root 'ThirdParty'
    if (!(Test-Path -LiteralPath $ThirdPartyRoot)) {
        $ThirdPartyRoot=Join-Path $root '../../../../../../ThirdParty'
    }
}
$deps=(Resolve-Path -LiteralPath $ThirdPartyRoot).Path
$tools=Join-Path $deps 'physics-tools'
$cmake=Join-Path $tools 'cmake-4.4.4-windows-x86_64/bin/cmake.exe'
$sdk=Join-Path $deps 'SOFA/sdk/SOFA_v26.06.00_Win64'
function Get-SourceHashes {
    $hashes=[ordered]@{}
    foreach($file in Get-ChildItem -LiteralPath $native -File | Sort-Object Name) {
        if($file.Extension -in @('.cpp','.h') -or $file.Name -eq 'CMakeLists.txt'){
            $hashes['Physics/'+$file.Name]=(Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()
        }
    }
    foreach($file in Get-ChildItem -LiteralPath (Join-Path $root 'Reference') -File | Sort-Object Name) {
        if($file.Extension -in @('.cpp','.h')) {
            $hashes['Reference/'+$file.Name]=(Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()
        }
    }
    return $hashes
}
$sources=Get-SourceHashes
& $cmake -S $native -B "$native/build" -G 'Visual Studio 17 2022' -A x64 "-DSOFA_ROOT=$sdk" "-DEIGEN3_INCLUDE_DIR=$tools/eigen-3.4.0" "-DBOOST_ROOT=$tools/boost_1_87_0" "-DPHYSICS_TOOLS_INCLUDE=$tools"
if($LASTEXITCODE){throw 'Failed to configure the native solver'}
& $cmake --build "$native/build" --config Release --target LapPhysics --parallel 4
if($LASTEXITCODE){throw 'Failed to build the native solver'}
if(($sources | ConvertTo-Json -Compress) -cne ((Get-SourceHashes) | ConvertTo-Json -Compress)){throw 'Native sources changed during build'}
$runtime=Join-Path $native 'runtime'
# Reuse the unchanged, licensed DLL distribution. The new executable above is
# always compiled from this independent source root and is never inherited.
$runtimeBaselinePath=(Resolve-Path -LiteralPath $RuntimeBaseline).Path
foreach($file in Get-ChildItem -LiteralPath $runtimeBaselinePath -File) {
    if($file.Name -in @('LapPhysics.exe','build-info.json')) { continue }
    $destination=Join-Path $runtime $file.Name
    if(Test-Path -LiteralPath $destination) {
        if((Get-FileHash -LiteralPath $destination).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) { throw ('Runtime baseline collision: '+$file.Name) }
    } else { Copy-Item -LiteralPath $file.FullName -Destination $destination }
}
foreach($name in @('licenses','etc','configs','assets')) {
    $sourceDirectory=Join-Path $runtimeBaselinePath $name
    if(Test-Path -LiteralPath $sourceDirectory) {
        $destinationDirectory=Join-Path $runtime $name
        if(!(Test-Path -LiteralPath $destinationDirectory)) { Copy-Item -LiteralPath $sourceDirectory -Destination $destinationDirectory -Recurse }
    }
}
$exe=Get-Item -LiteralPath (Join-Path $runtime 'LapPhysics.exe')
$binaries=[ordered]@{}
foreach($file in Get-ChildItem -LiteralPath $runtime -File | Sort-Object Name){
    if($file.Extension -in @('.exe','.dll')){$binaries[$file.Name]=(Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()}
}
$receipt=[ordered]@{
    schema='endoforge.phase11.native-build.v1'; phase=11; solver_modes=@('FEM','XPBD','HYBRID','REFERENCE'); native_mode='--phase6'; protocol=5;
    executable_sha256=$binaries['LapPhysics.exe']; executable_source=$exe.FullName;
    executable_last_write_utc=$exe.LastWriteTimeUtc.ToString('o'); source_files_sha256=$sources;
    runtime_binary_files_sha256=$binaries; configured_toolchain='Visual Studio 17 2022 x64 Release, SOFA 26.06.00';
    runtime_dependency_baseline=$runtimeBaselinePath;
    generated_utc=[DateTime]::UtcNow.ToString('o')
}
$receipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $runtime 'build-info.json') -Encoding utf8
Write-Output ("Phase11 prototype native SHA256 " + $receipt.executable_sha256)
