# Shell integration

With shell integration, the terminal knows where each prompt, command and output begins, whether the
command failed, and which folder you are in. Mullion sets it up when it starts your shell. None of
your files are changed.

## What it is for

- Jumping from one command to the next (`scrollToMark`), and a mark in the scroll bar for each, if you
  turn that on in the profile.
- Selecting a whole command or its output.
- Being told when a command that ran for a while is done.
- Duplicated tabs and panes that open in the folder you are in.

## Which shells

| Shell | What the terminal knows |
|---|---|
| PowerShell 5.1 and 7 | Everything |
| bash, zsh and fish in WSL | Everything |
| Git Bash | Everything |
| cmd | Where each prompt is, and the folder. Not whether a command failed |

This happens only when the profile's command line starts the shell and nothing else, such as
`pwsh.exe -NoLogo` or `wsl.exe -d Ubuntu`. A command line with a command or a script of its own runs
exactly as you wrote it.

A shell that already does this, from your own profile or from a prompt such as Oh My Posh, is left
alone.

## Turn it off

Turn off **Profiles → Advanced → Set up shell integration** for one profile, or under *Defaults* for
all. In `settings.json` this is `"shellIntegration": false`. It applies to new tabs.

## Good to know

- PowerShell starts without the lines about its version.
- Over SSH, the shell on the other computer is not set up.
- In a WSL distribution that can't see Windows' drives, the shell starts without it.

## See also

- [Tabs and the tab strip](tab-strip.md) — be told when text appears.
- [Session restore](session-restore.md) — what comes back when the terminal starts.
