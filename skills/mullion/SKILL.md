---
name: mullion
description: Use to reach a tab or pane in Mullion (a Windows Terminal fork) from outside it, from Windows or WSL: "send it to the Mullion session", "what is that Mullion tab doing", "read the pane in Mullion", "focus that tab", or an agent session that runs in a Mullion tab. Wraps Mullion's control pipe. Not for changing Mullion's own code.
---

# Mullion control pipe

Every Mullion process hosts `\\.\pipe\wt-control-<pid>`. Through it a process run by the same
user can list every pane, read a pane's screen, type into one pane, and focus a pane, without
touching the keyboard. The protocol is `doc/control-pipe.md` in the Mullion repo
(https://github.com/aylith-labs/mullion/blob/main/doc/control-pipe.md).

An agent session running in a Mullion tab is not reachable through agent-to-agent messaging that
only knows its own harness. This pipe is the way in.

## The script

The skill ships `scripts/mullion-pipe.ps1` (Windows PowerShell 5.1 or PowerShell 7) and
`scripts/mullion-pipe` (bash, for WSL: WSL cannot open a Windows named pipe, so it hands each
request to `powershell.exe`). Both take the same commands. Call them by path, from this skill's
own directory:

```bash
# WSL
M="bash $HOME/.claude/skills/mullion/scripts/mullion-pipe"
```

```powershell
# Windows
$M = "$HOME\.claude\skills\mullion\scripts\mullion-pipe.ps1"   # run as: & $M list
```

```text
list [text]                   panes, one JSON line each; only those whose screen contains [text]
read <pane> [lines]           a pane's screen text (default 40 lines)
send <pane> <guard> <text>    types <text>, then Enter as a separate write, only if <guard> is on screen
focus <pane|session-guid>     selects the pane's tab and raises its window
skill                         prints this file, as the running Mullion ships it
install-skill                 installs this skill into every agent harness Mullion finds
```

A pane id is `<window>.<tab>.<pane>`. Two Mullion processes can both have a `1.1.0`, so `list`
prints `terminal` (the Mullion process id) too, and any command takes `<terminal>:<pane>` to
talk to just that process.

Every request carries a `reason` and a `caller`, and both are recorded in Mullion's Activity log
and its tab-row badge. Set `MULLION_REASON` to say why, in words a person reading that log would
understand. The caller is filled in for you; set `MULLION_CALLER` to name your program better.

## Finding a session

`list <text>` with something only that session shows on screen: its session id if its status line
prints one, or a title. `session` in the output is Mullion's `WT_SESSION`, not an agent's session
id. Then `read` the pane and confirm it is the right one before sending anything.

## Sending a task to a session

1. **Read first.** Send only when the agent's prompt is empty and nothing is running (no spinner,
   no "esc to interrupt"). A dialog or a half-typed prompt belongs to the user.
2. **Guard on something unique to that session**, normally its session id. If the tab moved or
   closed between `list` and `send`, the guard answers `needle-gone` and nothing is typed.
3. **Say who it is from.** Typed text arrives as the user's own turn, so start it with
   `[Relayed from another agent session on the user's request]`.
4. **Keep it one line.** For a long task, write a brief to a file both sides can read and send
   `Read <path> and do it end to end`.
5. **Read again** a few seconds later. `{"ok":true}` only means the text arrived; the read shows
   it was submitted and picked up.

## Rules

- Never type into a pane that is a plain shell unless the user asked for that exact command
  there: text sent to a shell runs.
- `focus` moves the user's focus and raises a window. Use it only when they ask to see something.
- The pipe exists only while `controlPipe` is not `false` in Mullion's settings. No pipe at all
  means Mullion is not running or the setting is off.

## Keeping this skill current

`install-skill` copies the skill Mullion carries into each Claude Code config folder it finds
(`~/.claude` and every folder in `~/.claude-profiles`, on Windows and in each WSL distribution),
replacing what was there. Run it again after updating Mullion. `skill` prints the running
Mullion's copy, which is newer than an installed one whenever the two differ.
