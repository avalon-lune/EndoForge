param(
    [string]$PackageRoot = $PSScriptRoot,
    [ValidateSet('FEM','XPBD','HYBRID')][string]$SolverMode = 'FEM',
    [switch]$LapAutoExit,
    [switch]$LapPhase9Test,
    [switch]$Diagnostic,
    [switch]$LatencyTrace,
    [ValidateRange(1,600)][int]$LatencySeconds = 180,
    [switch]$Video,
    [switch]$ShapeReview,
    [string]$LapCaptureDir = '',
    [ValidateRange(1025,65535)][int]$PhysicsPort = 47510,
    [ValidateRange(0,65535)][int]$GamePhysicsPort = 0,
    [string]$ReplayRecording = '',
    [string]$SessionDirectory = '',
    [string]$TrainerLog = '',
    [string[]]$ExtraUnrealArguments = @(),
    [string]$ExtraUnrealArgumentsFile = '',
    [ValidateRange(0,3600)][int]$SessionTimeoutSeconds = 0,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
$SolverMode = $SolverMode.ToUpperInvariant()
$PackageRoot = [IO.Path]::GetFullPath($PackageRoot)
$PhysicsDirectory = if ($SolverMode -eq 'HYBRID') { 'PhysicsHybrid' } else { 'Physics' }
$PhysicsExecutable = Join-Path $PackageRoot ($PhysicsDirectory+'/LapPhysics.exe')
$SolverArguments = @('--solver',$SolverMode)
if ($SolverMode -eq 'HYBRID') {
    $SolverArguments += @('--hybrid-corrections','3','--hybrid-linear-iterations','0','--frame-force-audit','on')
}
$TrainerExecutable = Join-Path $PackageRoot 'LapTrainer/Binaries/Win64/LapTrainer.exe'
$AnatomyDirectory = Join-Path $PackageRoot 'Assets/Phase9'
$Mesh = Join-Path $AnatomyDirectory 'physics-mesh.json'
$EffectiveGamePort = if ($GamePhysicsPort -eq 0) { $PhysicsPort } else { $GamePhysicsPort }
if ($EffectiveGamePort -lt 1025) { throw 'GamePhysicsPort must be 0 or a valid loopback port.' }
if ($ExtraUnrealArgumentsFile) {
    $ArgumentsPath = [IO.Path]::GetFullPath($ExtraUnrealArgumentsFile)
    $ArgumentsText = Get-Content -LiteralPath $ArgumentsPath -Raw
    if (-not $ArgumentsText.Trim().StartsWith('[')) { throw 'ExtraUnrealArgumentsFile must contain a JSON array.' }
    # Windows PowerShell preserves an empty JSON array as one pipeline object.
    # Handle only the empty-array spelling specially; [null] remains invalid.
    $FileArguments = @()
    if ($ArgumentsText -notmatch '^\s*\[\s*\]\s*$') { $FileArguments = $ArgumentsText | ConvertFrom-Json }
    if ($FileArguments.Count -gt 64) { throw 'Too many extra Unreal arguments.' }
    foreach ($FileArgument in $FileArguments) {
        if ($FileArgument -isnot [string] -or $FileArgument.Length -gt 4096) { throw 'ExtraUnrealArgumentsFile must contain a JSON array of bounded strings.' }
        $ExtraUnrealArguments += $FileArgument
    }
}
$Build = Get-Content -LiteralPath (Join-Path $PackageRoot 'phase11-build-receipt.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($Build.phase -ne 11 -or $Build.solver_modes -notcontains $SolverMode) { throw 'Invalid Phase 11 build receipt.' }
$ModeRecord = $Build.native.$SolverMode
$Endpoints = @(
    @{ file=$PhysicsExecutable; sha=$ModeRecord.sha256 }
    @{ file=$TrainerExecutable; sha=$Build.game_executable_sha256 }
    @{ file=$Mesh; sha=$Build.mesh_sha256 }
)
foreach ($Endpoint in $Endpoints) {
    if ((Get-FileHash -LiteralPath $Endpoint.file -Algorithm SHA256).Hash -ne $Endpoint.sha) {
        throw ("Package identity check failed for " + $Endpoint.file)
    }
}
if ($DryRun) {
    [ordered]@{phase=11;solver_mode=$SolverMode;package_root=$PackageRoot;physics_executable=$PhysicsExecutable;trainer_executable=$TrainerExecutable;native_mode='--phase6';native_solver_arguments=$SolverArguments;native_sha256=$ModeRecord.sha256;game_sha256=$Build.game_executable_sha256;mesh_sha256=$Build.mesh_sha256;mesh=$Mesh;anatomy=$AnatomyDirectory;ue_selector='-LapPhase9';ue_solver_argument=('-LapSolverMode='+$SolverMode);port=$PhysicsPort;game_physics_port=$EffectiveGamePort;session_directory=$SessionDirectory;trainer_log=$TrainerLog;diagnostic=($Diagnostic -or $LapPhase9Test -or $Video -or $ShapeReview);latency_trace=$LatencyTrace;extra_unreal_arguments=$ExtraUnrealArguments;physical_qualification='See Phase 11 verification receipts for tested model and scope.';launches_process=$false} | ConvertTo-Json -Depth 5
    return
}
if (($Video -or $ShapeReview) -and -not $LapPhase9Test) { throw '-Video and -ShapeReview require -LapPhase9Test for the bounded diagnostic sequence.' }
. (Join-Path $PSScriptRoot 'Phase10ProcessPolicy.ps1')
$PhysicsProcess = $null
$Game = $null
$TranscriptStarted = $false
$LauncherExitCode = 0
$LaunchReceiptPath = $null
$LaunchReceipt = $null
function Write-EndoForgeLaunchReceipt {
    param([string]$Path, $Record)
    $Temporary = $Path + '.writing'
    $Text = $Record | ConvertTo-Json -Depth 6
    [IO.File]::WriteAllText($Temporary,$Text,[Text.UTF8Encoding]::new($false))
    # Readers can keep the previous complete JSON while the new receipt is
    # prepared. Brief sharing conflicts must not abort a running Game.
    for ($Attempt=0; $Attempt -lt 40; $Attempt++) {
        try {
            if ([IO.File]::Exists($Path)) { [IO.File]::Replace($Temporary,$Path,[NullString]::Value) }
            else { [IO.File]::Move($Temporary,$Path) }
            return
        } catch [IO.IOException] {
            if ($Attempt -eq 39) { throw }
            Start-Sleep -Milliseconds 25
        }
    }
}
try {
    foreach ($Path in @($PhysicsExecutable,$TrainerExecutable,$Mesh,(Join-Path $AnatomyDirectory 'scene.json'))) {
        if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing package file: $Path. Extract the complete archive." }
    }
    if ($PhysicsPort -lt 1025 -or $PhysicsPort -gt 65535) { throw 'Invalid physics port' }
    $Listeners = [Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners()
    if (@($Listeners | Where-Object Port -eq $PhysicsPort).Count) { throw "Port $PhysicsPort is already in use; no existing process was stopped." }
    $Stamp = (Get-Date -Format 'yyyyMMdd-HHmmss-fff')+'-'+$SolverMode
    $Logs = Join-Path $PackageRoot 'Logs'
    $Sessions = Join-Path $PackageRoot ('Sessions/' + $SolverMode + '/' + $Stamp)
    if ($SessionDirectory) {
        $Sessions = [IO.Path]::GetFullPath($SessionDirectory)
        if (Test-Path -LiteralPath $Sessions) { throw 'An explicit SessionDirectory must be fresh.' }
    }
    New-Item -ItemType Directory -Path $Logs,$Sessions -Force | Out-Null
    Start-Transcript -Path (Join-Path $Logs ($Stamp+'-launcher.log')) | Out-Null
    $TranscriptStarted = $true
    if ($ReplayRecording) {
        $ReplayPath = [IO.Path]::GetFullPath($ReplayRecording)
        if (-not (Test-Path -LiteralPath $ReplayPath -PathType Leaf)) { throw 'Recording not found' }
        Copy-Item -LiteralPath $ReplayPath -Destination (Join-Path $Sessions 'last-session.json')
        Write-Host 'Recording staged. F6 requests native model/version validation and replay.'
    }
    Write-Host ('PHASE11_SESSION_DIR=' + $Sessions)
    Write-Host ('PHASE11_SOLVER_MODE=' + $SolverMode)
    $LaunchReceiptPath = Join-Path $Sessions 'launch.json'
    $ActualTrainerLogPath = if ($TrainerLog) { [IO.Path]::GetFullPath($TrainerLog) } else { Join-Path $Logs ($Stamp+'-trainer.log') }
    New-Item -ItemType Directory -Path (Split-Path -Parent $ActualTrainerLogPath) -Force | Out-Null
    $LaunchReceipt = [ordered]@{schema='endoforge.phase11.launch.v1';phase=11;requested_solver=$SolverMode;actual_solver=$null;native_mode='--phase6';native_solver_argument=('--solver '+$SolverMode);native_solver_arguments=$SolverArguments;mesh_sha256=$Build.mesh_sha256;ue_solver_argument=('-LapSolverMode='+$SolverMode);package_root=$PackageRoot;session_directory=$Sessions;physics_port=$PhysicsPort;game_physics_port=$EffectiveGamePort;physics_executable=$PhysicsExecutable;game_executable=$TrainerExecutable;trainer_log=$ActualTrainerLogPath;physics_sha256=(Get-FileHash -LiteralPath $PhysicsExecutable).Hash.ToLowerInvariant();game_sha256=(Get-FileHash -LiteralPath $TrainerExecutable).Hash.ToLowerInvariant();launcher_process_id=$PID;launcher_executable=[Diagnostics.Process]::GetCurrentProcess().MainModule.FileName;native_process_id=$null;game_process_id=$null;native_exit_code=$null;game_exit_code=$null;started_at_utc=[DateTime]::UtcNow.ToString('o');completed_at_utc=$null;exit_code=$null}
    Write-EndoForgeLaunchReceipt -Path $LaunchReceiptPath -Record $LaunchReceipt
    $NativeArgs = @('--phase6') + $SolverArguments + @('--port',"$PhysicsPort",'--mesh',('"'+$Mesh+'"'),'--session-dir',('"'+$Sessions+'"'),'--exit-after-client')
    $OwnedLaunchStarted = [DateTime]::UtcNow
    $PhysicsProcess = Start-Process -FilePath $PhysicsExecutable -ArgumentList $NativeArgs -WorkingDirectory (Split-Path -Parent $PhysicsExecutable) -WindowStyle Hidden -RedirectStandardOutput (Join-Path $Logs ($Stamp+'-physics.stdout.log')) -RedirectStandardError (Join-Path $Logs ($Stamp+'-physics.stderr.log')) -PassThru
    $NativeHandle = $PhysicsProcess.Handle
    $LaunchReceipt.native_process_id=$PhysicsProcess.Id
    $LaunchReceipt['native_priority_policy'] = Set-EndoForgeOwnedPriorityPolicy -Process $PhysicsProcess -ExpectedExecutable $PhysicsExecutable -CreatedAfterUtc $OwnedLaunchStarted -RequestedPriority AboveNormal
    Write-EndoForgeLaunchReceipt -Path $LaunchReceiptPath -Record $LaunchReceipt
    Set-EndoForgeOwnedTimerPolicy -Process $PhysicsProcess -ExpectedExecutable $PhysicsExecutable -CreatedAfterUtc $OwnedLaunchStarted -Receipt (Join-Path $Logs ($Stamp+'-physics-timer-policy.json')) | Out-Null
    $Deadline = [DateTime]::UtcNow.AddSeconds(60)
    $Ready = $false
    while ([DateTime]::UtcNow -lt $Deadline) {
        $PhysicsProcess.Refresh()
        if ($PhysicsProcess.HasExited) { throw "Physics exited during startup: $($PhysicsProcess.ExitCode)" }
        $Owners = @(Get-NetTCPConnection -LocalPort $PhysicsPort -State Listen -ErrorAction SilentlyContinue)
        if (@($Owners | Where-Object OwningProcess -eq $PhysicsProcess.Id).Count) { $Ready=$true; break }
        if ($Owners.Count) { throw 'Another process acquired the requested port' }
        Start-Sleep -Milliseconds 150
    }
    if (-not $Ready) { throw 'Physics startup timed out' }
    $AnatomyArgument = $AnatomyDirectory.Replace('\','/')
    $LogArgument = $ActualTrainerLogPath.Replace('\','/')
    $GameArgs = @('-LapPhase9',('-LapSolverMode='+$SolverMode),('-LapPhysicsPort='+$EffectiveGamePort),('-LapAnatomyDir="'+$AnatomyArgument+'"'),'-windowed','-d3d12','-ResX=1920','-ResY=1080',('-abslog="'+$LogArgument+'"'))
    if ($LapAutoExit) { $GameArgs += '-LapAutoExit' }
    if ($LatencyTrace) { $GameArgs += @('-LapLatencyTrace',('-LapLatencySeconds='+$LatencySeconds)) }
    if ($LapPhase9Test) { $GameArgs += '-LapPhase9Test' }
    if ($Diagnostic -or $LapPhase9Test -or $Video -or $ShapeReview) { $GameArgs += '-LapDiagnostic' }
    if ($Video) { $GameArgs += '-LapPhase9Video' }
    if ($ShapeReview) { $GameArgs += '-LapPhase9ShapeReview' }
    foreach ($Argument in $ExtraUnrealArguments) {
        if ($Argument -match '^-(LapSolverMode|LapPhysicsPort|LapAnatomyDir)=') { throw 'Solver, port and anatomy are set by the launcher parameters.' }
        if ($Argument.Contains('"')) { throw 'ExtraUnrealArguments must not contain embedded double quotes.' }
        if ($Argument -match '\s') {
            $Equals = $Argument.IndexOf('=')
            if ($Argument.StartsWith('-') -and $Equals -gt 0) { $GameArgs += $Argument.Substring(0,$Equals+1) + '"' + $Argument.Substring($Equals+1) + '"' }
            else { $GameArgs += '"' + $Argument + '"' }
        } else { $GameArgs += $Argument }
    }
    if ($LapCaptureDir) {
        if ($LapCaptureDir.Contains('"')) { throw 'Invalid capture path' }
        $CapturePath = [IO.Path]::GetFullPath($LapCaptureDir)
        New-Item -ItemType Directory -Path $CapturePath -Force | Out-Null
        $GameArgs += ('-LapCaptureDir="'+$CapturePath.TrimEnd('\').Replace('\','/')+'"')
    }
    Write-Host "Starting EndoForge Phase 11 ($SolverMode). Close the game or press F10 to finish."
    # Launch the actual game endpoint so its handle, timing policy and exit code
    # belong to the simulation window rather than the bootstrap executable.
    $GameWindow = if ($LapPhase9Test) { 'Hidden' } else { 'Normal' }
    $Game = Start-Process -FilePath $TrainerExecutable -WorkingDirectory $PackageRoot -ArgumentList $GameArgs -WindowStyle $GameWindow -PassThru
    $GameHandle = $Game.Handle
    $LaunchReceipt.game_process_id=$Game.Id
    $LaunchReceipt['game_priority_policy'] = Set-EndoForgeOwnedPriorityPolicy -Process $Game -ExpectedExecutable $TrainerExecutable -CreatedAfterUtc $OwnedLaunchStarted -RequestedPriority Normal
    Write-EndoForgeLaunchReceipt -Path $LaunchReceiptPath -Record $LaunchReceipt
    Set-EndoForgeOwnedTimerPolicy -Process $Game -ExpectedExecutable $TrainerExecutable -CreatedAfterUtc $OwnedLaunchStarted -Receipt (Join-Path $Logs ($Stamp+'-trainer-timer-policy.json')) | Out-Null
    if ($SessionTimeoutSeconds -gt 0) {
        if (-not $Game.WaitForExit($SessionTimeoutSeconds*1000)) {
            throw "Owned game session exceeded $SessionTimeoutSeconds seconds."
        }
    } else { $Game.WaitForExit() }
    $Game.Refresh()
    if ($Game.ExitCode -ne 0) { throw "Game exited with code $($Game.ExitCode)" }
}
catch { $LauncherExitCode=1; Write-Host $_.Exception.Message -ForegroundColor Red }
finally {
    if ($null -ne $Game) {
        try {
            $Game.Refresh()
            if (-not $Game.HasExited) {
                # Only this launcher's actual game handle is eligible for cleanup.
                $Game.CloseMainWindow() | Out-Null
                if (-not $Game.WaitForExit(5000)) { $Game.Kill(); $Game.WaitForExit() }
                $LauncherExitCode=1
                Write-Warning 'Owned game process was closed after an abnormal launcher exit.'
            }
        }
        catch { $LauncherExitCode=1; Write-Warning $_.Exception.Message }
        finally { try { $Game.Refresh(); if ($Game.HasExited) { $LaunchReceipt.game_exit_code=$Game.ExitCode } } catch {}; $Game.Dispose() }
    }
    if ($null -ne $PhysicsProcess) {
        try {
            if (-not $PhysicsProcess.WaitForExit(15000)) {
                $PhysicsProcess.Kill(); $PhysicsProcess.WaitForExit(5000) | Out-Null
                $LauncherExitCode=1
                Write-Warning 'Owned physics process did not flush and exit before the timeout.'
            }
            else {
                $PhysicsProcess.WaitForExit()
                Write-Host ('PHASE11_PHYSICS_EXIT_CODE='+$PhysicsProcess.ExitCode)
                $LaunchReceipt.native_exit_code=$PhysicsProcess.ExitCode
                if ($PhysicsProcess.ExitCode -ne 0) { $LauncherExitCode=1 }
            }
        }
        catch { $LauncherExitCode=1; Write-Warning $_.Exception.Message }
        try { $PhysicsProcess.Refresh(); if ($PhysicsProcess.HasExited) { $LaunchReceipt.native_exit_code=$PhysicsProcess.ExitCode } } catch {}
        $PhysicsProcess.Dispose()
    }
    if ($LaunchReceiptPath -and $null -ne $LaunchReceipt) {
        $TrainerLogPath = $ActualTrainerLogPath
        if (Test-Path -LiteralPath $TrainerLogPath -PathType Leaf) {
            $TrainerText = [IO.File]::ReadAllText($TrainerLogPath)
            $SolverMatch = [regex]::Match($TrainerText,'LAP_SOLVER actual=(FEM|XPBD|HYBRID) requested=(FEM|XPBD|HYBRID) verified=1')
            if ($SolverMatch.Success) {
                $LaunchReceipt.actual_solver=$SolverMatch.Groups[1].Value
                if ($LaunchReceipt.actual_solver -ne $SolverMode -or $SolverMatch.Groups[2].Value -ne $SolverMode) { $LauncherExitCode=1 }
            } else {
                $LauncherExitCode=1
                Write-Warning 'Game did not verify the actual native solver identity.'
            }
        } else { $LauncherExitCode=1 }
        $LaunchReceipt.completed_at_utc=[DateTime]::UtcNow.ToString('o')
        $LaunchReceipt.exit_code=$LauncherExitCode
        Write-EndoForgeLaunchReceipt -Path $LaunchReceiptPath -Record $LaunchReceipt
    }
    if ($TranscriptStarted) { Stop-Transcript | Out-Null }
}
exit $LauncherExitCode
