<#
.SYNOPSIS
    Says whether a crash of a running process would leave a record.
.DESCRIPTION
    A process inherits its error mode from whatever starts it. With SEM_NOGPFAULTERRORBOX (2)
    in it, a crash leaves no Application Error event and no dump. Reads only; it changes
    nothing in the process.
.EXAMPLE
    pwsh Get-ErrorMode.ps1 -Id 12345
#>
param([Parameter(Mandatory)][int]$Id)
$ErrorActionPreference = 'Stop'
Add-Type -Namespace ErrorModeOf -Name Native -MemberDefinition @'
[DllImport("ntdll.dll")] public static extern int NtQueryInformationProcess(IntPtr process, int what, out uint value, int size, out int used);
'@
$process = [Diagnostics.Process]::GetProcessById($Id)
$value = [uint32]0
$used = 0
# 12 is ProcessDefaultHardErrorMode. Its lowest bit is SEM_FAILCRITICALERRORS turned around.
$status = [ErrorModeOf.Native]::NtQueryInformationProcess($process.Handle, 12, [ref]$value, 4, [ref]$used)
if ($status) { throw ('NtQueryInformationProcess: 0x{0:X8}' -f $status) }
$mode = $value -bxor 1
[pscustomobject]@{ Id = $Id; Name = $process.ProcessName; ErrorMode = $mode; CrashLeavesRecord = -not ($mode -band 2) }
