# Shell integration for PowerShell, 5.1 and later. Mullion runs this once, after your profile, when
# the shell starts. It changes nothing on disk.
#
# It tells the terminal where each prompt, command and output begins (OSC 133), how the command
# ended, and which folder the shell is in (OSC 9;9). A prompt that does so itself is left alone.
#
# ASCII only, and nothing that constrained language mode refuses.

if (-not $Global:__Mullion) {
    $Global:__Mullion = @{
        Prompt   = $function:prompt
        ReadLine = $function:PSConsoleHostReadLine
        History  = -1
        First    = $true
        Esc      = [string][char]27
    }

    function Global:prompt {
        # Must come first: everything else changes it.
        $ok = $?
        $exit = $Global:LASTEXITCODE
        $m = $Global:__Mullion
        $e = $m.Esc
        $st = "$e\"

        $before = ''
        $last = Get-History -Count 1
        $id = if ($last) { $last.Id } else { 0 }
        if ($m.History -ge 0) {
            if ($id -eq $m.History) {
                # An empty line, or Ctrl+C.
                $before = "$e]133;D$st"
            }
            else {
                $code = if ($ok) { 0 } elseif ($exit) { $exit } else { 1 }
                $before = "$e]133;D;$code$st"
            }
        }
        $m.History = $id
        $before += "$e]133;A$st"

        $place = $ExecutionContext.SessionState.Path.CurrentLocation
        if ($place.Provider.Name -eq 'FileSystem') {
            $before += "$e]9;9;`"$($place.ProviderPath)`"$st"
        }

        # A prompt may write to the screen instead of returning text, so the mark has to be there
        # before it runs. The first time, it runs before we know whether it has marks of its own.
        if (-not $m.First) {
            Write-Host $before -NoNewline
            $before = ''
        }

        $Global:LASTEXITCODE = $exit
        if (-not $ok) {
            # Gives the prompt the same $? that we got.
            Write-Error '' -ErrorAction Ignore
        }
        $text = (& $m.Prompt) -join ''

        if ($m.First) {
            $m.First = $false
            if ($text -like '*]133;*') {
                $function:Global:prompt = $m.Prompt
                if ($m.ReadLine) { $function:Global:PSConsoleHostReadLine = $m.ReadLine }
                return $text
            }
        }
        # What PowerShell itself shows for a prompt that returns nothing.
        if (-not $text) { $text = 'PS>' }
        "$before$text$e]133;B$st"
    }

    if ($Global:__Mullion.ReadLine) {
        function Global:PSConsoleHostReadLine {
            $line = & $Global:__Mullion.ReadLine
            Write-Host "$($Global:__Mullion.Esc)]133;C$($Global:__Mullion.Esc)\" -NoNewline
            $line
        }
    }
}
Remove-Item Env:MULLION_SHELL_INTEGRATION -ErrorAction Ignore
