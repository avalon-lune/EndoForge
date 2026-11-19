# Process-scoped timing for a newly launched EndoForge endpoint on Windows.
# Windows 11 may ignore timeBeginPeriod requests for an invisible window.
# This honors the endpoint's existing requests; it does not request a global
# timer period or modify any other application. The separate priority policy
# below is also restricted to the retained newly launched endpoint handle.
# https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-setprocessinformation
if (-not ('EndoForgePhase10.ProcessTiming' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace EndoForgePhase10 {
    [StructLayout(LayoutKind.Sequential)]
    public struct PowerPolicy { public UInt32 Version, ControlMask, StateMask; }
    public static class ProcessTiming {
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool QueryFullProcessImageName(IntPtr process, UInt32 flags,
            System.Text.StringBuilder filename, ref UInt32 size);
        [DllImport("kernel32.dll", SetLastError=true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool GetProcessInformation(IntPtr process, int infoClass,
            ref PowerPolicy state, UInt32 size);
        [DllImport("kernel32.dll", SetLastError=true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool SetProcessInformation(IntPtr process, int infoClass,
            ref PowerPolicy state, UInt32 size);
        [DllImport("kernel32.dll", SetLastError=true)]
        public static extern UInt32 GetPriorityClass(IntPtr process);
        [DllImport("kernel32.dll", SetLastError=true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool SetPriorityClass(IntPtr process, UInt32 priorityClass);
    }
}
'@
}

function Set-EndoForgeOwnedPriorityPolicy {
    param(
        [Parameter(Mandatory=$true)][System.Diagnostics.Process]$Process,
        [Parameter(Mandatory=$true)][string]$ExpectedExecutable,
        [Parameter(Mandatory=$true)][DateTime]$CreatedAfterUtc,
        [Parameter(Mandatory=$true)][ValidateSet('Normal','AboveNormal')][string]$RequestedPriority
    )
    $Process.Refresh()
    $Handle = $Process.Handle
    $ImagePath = [Text.StringBuilder]::new(32768)
    $ImageLength = [uint32]$ImagePath.Capacity
    if (-not [EndoForgePhase10.ProcessTiming]::QueryFullProcessImageName($Handle,0,$ImagePath,[ref]$ImageLength)) {
        throw ('Priority policy refused: cannot verify owned process image (Win32 '+[Runtime.InteropServices.Marshal]::GetLastWin32Error()+').')
    }
    $ActualPath = [IO.Path]::GetFullPath($ImagePath.ToString())
    $ExpectedPath = [IO.Path]::GetFullPath($ExpectedExecutable)
    $Created = $Process.StartTime.ToUniversalTime()
    $RequiredName = if ($RequestedPriority -eq 'AboveNormal') { 'LapPhysics.exe' } else { 'LapTrainer.exe' }
    if ($Process.HasExited -or -not [String]::Equals($ActualPath,$ExpectedPath,[StringComparison]::OrdinalIgnoreCase) -or
        -not [String]::Equals([IO.Path]::GetFileName($ActualPath),$RequiredName,[StringComparison]::OrdinalIgnoreCase) -or
        $Created -lt $CreatedAfterUtc.ToUniversalTime()) {
        throw 'Priority policy refused: endpoint is not the expected newly launched native solver or Game.'
    }
    $Classes = @{32='Normal';64='Idle';128='High';256='RealTime';16384='BelowNormal';32768='AboveNormal'}
    $RequestedClass = if ($RequestedPriority -eq 'AboveNormal') { [uint32]32768 } else { [uint32]32 }
    $Before = [uint32]0
    $After = [uint32]0
    $ErrorCode = 0
    $Applied = $false
    $Reason = $null
    try {
      $Before = [EndoForgePhase10.ProcessTiming]::GetPriorityClass($Handle)
      $After = $Before
      $ErrorCode = if ($Before) { 0 } else { [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
      if (-not $Before) { $Reason = "GetPriorityClass unavailable (Win32 $ErrorCode); priority left unchanged." }
      else {
        $SetOk = [EndoForgePhase10.ProcessTiming]::SetPriorityClass($Handle,$RequestedClass)
        if (-not $SetOk) {
            $ErrorCode = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
            $Reason = "SetPriorityClass unavailable (Win32 $ErrorCode); previous priority retained."
        }
        $After = [EndoForgePhase10.ProcessTiming]::GetPriorityClass($Handle)
        $Applied = $SetOk -and $After -eq $RequestedClass
        if ($SetOk -and -not $Applied) {
            $ErrorCode = if ($After) { 0 } else { [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
            $Restored = [EndoForgePhase10.ProcessTiming]::SetPriorityClass($Handle,$Before)
            $After = [EndoForgePhase10.ProcessTiming]::GetPriorityClass($Handle)
            $Reason = "Priority readback did not confirm request (Win32 $ErrorCode); previous-priority restore attempted=$Restored."
        }
      }
    } catch {
        $Applied = $false
        $Reason = 'Priority API unavailable: '+$_.Exception.Message
        if ($Before) {
            try {
                $Restored = [EndoForgePhase10.ProcessTiming]::SetPriorityClass($Handle,$Before)
                $After = [EndoForgePhase10.ProcessTiming]::GetPriorityClass($Handle)
                $Reason += "; previous-priority restore attempted=$Restored."
            } catch { $After = [uint32]0; $Reason += '; effective priority unavailable.' }
        }
    }
    $Effective = if ($After -and $Classes.ContainsKey([int]$After)) { $Classes[[int]$After] } elseif ($After) { "Unknown($After)" } else { $null }
    $Previous = if ($Before -and $Classes.ContainsKey([int]$Before)) { $Classes[[int]$Before] } elseif ($Before) { "Unknown($Before)" } else { $null }
    $Record = [pscustomobject][ordered]@{
        schema='endoforge.phase10.owned-process-priority.v1';pid=$Process.Id;launcher_pid=$PID
        executable=$ActualPath;created_utc=$Created.ToString('o');verified_new_owned_process=$true
        requested_priority=$RequestedPriority;previous_priority=$Previous;effective_priority=$Effective
        requested_class=$RequestedClass;effective_class=$After;applied=$Applied;fallback=(-not $Applied)
        reason=$Reason;win32_error=$ErrorCode
        scope='Only the retained handle returned by this launcher for its verified new native solver or Game. Native AboveNormal; Game Normal. No affinity masks, system-wide priority or other-process changes.'
    }
    if (-not $Applied) { Write-Warning $Reason }
    return $Record
}

function Set-EndoForgeOwnedTimerPolicy {
    param(
        [Parameter(Mandatory=$true)][System.Diagnostics.Process]$Process,
        [Parameter(Mandatory=$true)][string]$ExpectedExecutable,
        [Parameter(Mandatory=$true)][DateTime]$CreatedAfterUtc,
        [Parameter(Mandatory=$true)][string]$Receipt
    )
    $Process.Refresh()
    $Handle = $Process.Handle # Keep the actual process object alive, never reopen a PID.
    # Read the image identity from the retained kernel handle. MainModule can
    # temporarily be empty while a newly started UE image initializes.
    $ImagePath = [Text.StringBuilder]::new(32768)
    $ImageLength = [uint32]$ImagePath.Capacity
    if (-not [EndoForgePhase10.ProcessTiming]::QueryFullProcessImageName($Handle,0,$ImagePath,[ref]$ImageLength)) {
        throw ('Cannot verify owned process image (Win32 '+[Runtime.InteropServices.Marshal]::GetLastWin32Error()+').')
    }
    $ActualPath = [IO.Path]::GetFullPath($ImagePath.ToString())
    $ExpectedPath = [IO.Path]::GetFullPath($ExpectedExecutable)
    $Created = $Process.StartTime.ToUniversalTime()
    if ($Process.HasExited -or -not [String]::Equals($ActualPath,$ExpectedPath,[StringComparison]::OrdinalIgnoreCase) -or $Created -lt $CreatedAfterUtc.ToUniversalTime()) {
        throw 'Timer policy refused: endpoint is not the expected newly launched process.'
    }
    $Before = New-Object EndoForgePhase10.PowerPolicy
    $Before.Version = 1
    $QueryOk = [EndoForgePhase10.ProcessTiming]::GetProcessInformation($Handle,4,[ref]$Before,12)
    $ErrorCode = if ($QueryOk) { 0 } else { [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
    $Applied = $false
    $After = New-Object EndoForgePhase10.PowerPolicy
    $After.Version = 1
    if ($QueryOk) {
        $Requested = New-Object EndoForgePhase10.PowerPolicy
        $Requested.Version = 1
        $Requested.ControlMask = $Before.ControlMask -bor 4
        $Requested.StateMask = $Before.StateMask -band ([uint32]4294967291)
        $SetOk = [EndoForgePhase10.ProcessTiming]::SetProcessInformation($Handle,4,[ref]$Requested,12)
        if (-not $SetOk) { $ErrorCode = [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
        else {
            $Readback = [EndoForgePhase10.ProcessTiming]::GetProcessInformation($Handle,4,[ref]$After,12)
            if (-not $Readback) { $ErrorCode = [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
            else { $Applied = $After.ControlMask -eq $Requested.ControlMask -and $After.StateMask -eq $Requested.StateMask }
        }
    }
    $Record = [ordered]@{
        schema='endoforge.phase10.owned-process-timer-policy.v1';pid=$Process.Id
        executable=$ActualPath;created_utc=$Created.ToString('o');verified_new_owned_process=$true
        before=[ordered]@{control_mask=$Before.ControlMask;state_mask=$Before.StateMask}
        after=[ordered]@{control_mask=$After.ControlMask;state_mask=$After.StateMask}
        applied=$Applied;win32_error=$ErrorCode
        scope='Only this newly launched endpoint honors its existing timer requests. Other power-policy bits are preserved. No global timer, priority or user-application changes. The policy ends with this process.'
    }
    $ReceiptPath = [IO.Path]::GetFullPath($Receipt)
    $Stream = [IO.File]::Open($ReceiptPath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
    try {
        $Bytes = [Text.Encoding]::UTF8.GetBytes(($Record | ConvertTo-Json -Depth 5))
        $Stream.Write($Bytes,0,$Bytes.Length)
    } finally { $Stream.Dispose() }
    if (-not $Applied) { Write-Warning "Endpoint timer policy unavailable (Win32 $ErrorCode); measured runtime performance still determines acceptance." }
    return [pscustomobject]$Record
}
