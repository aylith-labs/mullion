---
name: mullion
description: Use to reach a tab or pane in Mullion (a Windows Terminal fork) from outside it, from Windows or WSL: "send it to the Mullion session", "what is that Mullion tab doing", "read the pane in Mullion", "focus that tab", or an agent session that runs in a Mullion tab. Wraps Mullion's control pipe. Not for changing Mullion's own code.
---

# Mullion control pipe

Every Mullion process hosts `\\.\pipe\wt-control-<pid>`. Through it a process run by the same
user can list every pane, read a pane's screen, type into one pane, and focus a pane, without
touching the keyboard. Mullion may ask the person at the PC before it lets you type or focus. The protocol is `doc/control-pipe.md` in the Mullion repo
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
and its tab-row badge.

- `MULLION_REASON`: why, in words the person at the PC can decide by. `send` and `focus` refuse
  to run without it. Say what happens and what for: "Run the tests again after the fix in
  `parser.ts`", not "type into pane 1.0.3". Up to 2,000 characters; bold, italics, code, lists and
  links in Markdown are shown as such, pictures and HTML are not.
- `MULLION_CALLER`: who is asking. What stands before the first comma or bracket is the name in
  the question, so begin with your own: `MULLION_CALLER="Claude Code, session 6f1a (pid 4242)"`.
- `MULLION_ORIGIN_NAME`: the title of your session, as the person knows it: `"Check the staging
  login"`. Set it on every call. The question then says "Started by Check the staging login in
  ~/projects/shop", so they know which of their sessions is asking.
- `MULLION_ORIGIN_URL`: only if you have a link to your session (`https` or `stith`). The name in
  the question then leads there.

In Claude Code and Codex the scripts add the agent, the folder and the Mullion tab to that by
themselves. All of it only tells the person who started the request; it gets nothing allowed.
Don't make anything up in it.

## When Mullion asks first

Asking is on by default. Then `send` and `focus` wait until the person answers, for up to 60 seconds (30
to 300 in Mullion's settings). Give the command that long. Reading is normally not asked about.

| Answer | What to do |
|---|---|
| `denied` | The person said no. Don't send it again; tell them what you wanted and carry on without it. |
| `no-answer` | Nobody answered or nobody is there. Go on with other work and try once more later. |
| `blocked` | You, or this kind of request, are blocked. Stop using it. Don't come back under another name. |
| `busy` | Too much is waiting already. Wait for what you have asked. |
| `changed` | What your action would close kept changing while the person was asked. Look at the tab again first. |

**Keys.** Windows can't tell one script from another, so an "always" for a script comes as a key.
Set `MULLION_KEEP_KEY=1` only if you can keep one for later requests; the answer may then print
`key: mk_...@...` on stderr. From then on set `MULLION_KEY` to all of that for each call. The part
behind the `@` says which Mullion it is for; the scripts send it to no other. `send` and `focus` send
nothing to a pipe that isn't Mullion's, and say so. Keep it where only you
use it. Never put it in this skill's folder, a repository, a log or a message, and never use a key
another program was given: whoever has it may do what you may.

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
- Don't get around a question: not with another way to type, not by changing Mullion's settings or
  its `outside-control.json`.
- The pipe exists only while `controlPipe` is not `false` in Mullion's settings. No pipe at all
  means Mullion is not running or the setting is off.

## Keeping this skill current

`install-skill` copies the skill Mullion carries into each Claude Code config folder it finds
(`~/.claude` and every folder in `~/.claude-profiles`, on Windows and in each WSL distribution),
replacing what was there. Run it again after updating Mullion. `skill` prints the running
Mullion's copy, which is newer than an installed one whenever the two differ.
