# Says in the job summary what failed: the step, the stack with the names from this build's own symbols,
# and where the screenshot and the dump are. Nobody has to build anything to find out.
#
#   Explain.ps1 -Build <run id> [-Repo <owner/name>]   after a script of this folder has failed
param([Parameter(Mandatory)][string]$Build, [string]$Repo = $env:GITHUB_REPOSITORY, [string]$Results = 'C:\results')
$ErrorActionPreference = 'Stop'

$lines = [Collections.Generic.List[string]]::new()
if (-not (Test-Path "$Results\failures.json"))
{
    $lines.Add('### The check itself did not run to its end')
    $lines.Add('There is no record of a failure, so look at the log of the step "Check".')
    if (Test-Path "$Results\steps.txt") { $lines.Add("Its last steps:`n`n``````text"); $lines.AddRange([string[]](Get-Content "$Results\steps.txt" -Tail 10)); $lines.Add('```') }
}
else
{
    $failures = @(Get-Content -Raw "$Results\failures.json" | ConvertFrom-Json)
    $symbols = 'C:\symbols'
    $cdb = Get-Item 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe' -ErrorAction SilentlyContinue
    if ($failures.dump -match '.' -and -not (Test-Path $symbols))
    {
        gh run download $Build --repo $Repo --name dev-symbols --dir $symbols
        if ($LASTEXITCODE) { $lines.Add("The symbols of run $Build are gone, so the functions of Mullion have no names here.") }
    }
    $told = [Collections.Generic.HashSet[string]]::new()
    foreach ($failure in $failures)
    {
        $lines.Add("### $($failure.suite): $($failure.step)")
        $lines.Add("**$($failure.process) $($failure.kind)** $($failure.exitCode) $($failure.why)".Replace('`', "'"))
        $lines.Add('')
        $files = @($failure.screen)
        if ($failure.dump) { $files += "dumps/$($failure.dump)" }
        $lines.Add("The step before: $($failure.before). In the artifact: $($files -join ', ')")
        $dump = "$Results\dumps\$($failure.dump)"
        if (-not $failure.dump -or -not (Test-Path $dump)) { continue }
        if (-not $cdb) { $lines.Add('There is no cdb on this runner, so there is no stack.'); continue }

        # Symbols of Windows come from Microsoft and can take minutes, so only the exported names are used.
        # A XAML error ends the process somewhere else than where it happened. Windows keeps those first
        # stacks beside the exception, as a list of addresses, with this code.
        $stowed = '.if (@$exr_code == 0xc000027b) { .echo ==== first; r $t0 = @$exr_param0; r $t1 = @$exr_param1; .for (r $t2 = 0; @$t2 < @$t1; r $t2 = @$t2 + 1) { r $t3 = poi(@$t0 + 8 * @$t2); .printf "error %x\n", dwo(@$t3 + 8); dps poi(@$t3 + 0x20) L dwo(@$t3 + 0x1c) } }'
        $ask = $failure.kind -eq 'hangs' ? '~0s; k 60; ~*k 25; q' : ".exr -1; .ecxr; k 60; $stowed; q"
        $text = @('q' | & $cdb -z $dump -y $symbols -c ".lines -e; .symopt+ 0x40; $ask" 2>&1 | ForEach-Object { "$_" })
        $text | Set-Content "$Results\$($failure.dump).txt"
        $frames = @($text | Where-Object { $_ -match '^(\(Inline Function\)|[0-9a-f]+`[0-9a-f]+)\s+([0-9a-f]+|-+)`([0-9a-f]+|-+)\s+\w+!|^error ' } | ForEach-Object { $_ -replace '^(\(Inline Function\)|[0-9a-f]+`[0-9a-f]+)\s+\S+\s+' -replace 'D:\\a\\mullion\\mullion\\' })
        # Those first stacks tell more than where it ended.
        $first = [Array]::FindIndex([string[]]$frames, [Predicate[string]] { $args[0] -match '^error ' })
        if ($first -gt 0) { $frames = $frames[$first..($frames.Count - 1)] + $frames[0..($first - 1)] }
        # Not the small functions that C++/WinRT makes around every call.
        $ours = [string]($frames | Where-Object { $_ -match '^(TerminalApp|mullion\w*|OpenConsole|Microsoft_Terminal_\w+)!.* \[' -and $_ -notmatch 'Generated Files|\\packages\\|winrt::impl::|\\wil\\|\\vctools\\' } | Select-Object -First 1)
        $lines.Add('')
        $lines.Add($ours ? "**$ours**" : 'None of Mullion''s own functions is in this stack.')
        $lines.Add('')
        if (-not $told.Add($ours) -and $ours) { $lines.Add('The same as above.'); continue }
        $lines.Add('<details open><summary>Stack</summary>')
        $lines.Add('')
        $lines.Add('```text')
        $lines.AddRange([string[]]@($frames | Select-Object -First 70))
        $lines.Add('```')
        $lines.Add('</details>')
        $lines.Add('')
    }
}
$lines | ForEach-Object { $_ }
if ($env:GITHUB_STEP_SUMMARY) { $lines | Add-Content $env:GITHUB_STEP_SUMMARY -Encoding utf8 }
