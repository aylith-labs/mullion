# Session restore

Session restore decides what comes back when the Terminal starts: which windows and panes,
what was on screen in them, and which of the programs that were running are started again.

One setting governs all of it — **When Terminal starts** — and everything else on the page
follows from what you choose there.

## When Terminal starts

| Choice | Comes back |
|---|---|
| Open a tab with the default profile | Nothing. A fresh window, every time. |
| Open windows from a previous session | The windows and panes you had, empty. |
| Restore window layout | The layout, with no scrollback. |
| Restore window layout and content | The layout *and* what was on screen in each pane. |

Only the last one restores pane contents, so *Saving pane contents* below has no effect
under the others. *Resume programs* needs a layout to put programs back into, so it is off
entirely under "Open a tab with the default profile".

Every window comes back, not only the one that closed last. Windows closed one right after
another, less than half a minute apart, count as one session, so it does not matter which of
them you close first.

## Reopening a closed window

Closed a window you still needed, while others are open? The window button at the start of the
tab row has **Recently closed windows**. Choosing one opens it where it was, with its tabs and
panes, and starts what *Resume programs* below would start. The last ten are kept, also after
a restart.

The action **Restore the last closed pane, tab or window** (`restoreLastClosed`) does the same
from the command palette or a key of your choice: first what was closed in this window, then the
last closed window.

What was on screen comes back too, under "Restore window layout and content". A window whose
last tab closed on its own is not in the list, and neither is one you gave a name: that one is
in the same menu, under its name.

## Resume programs

Restoring a layout gives you the panes back; resuming programs puts something in them. Each
category is separate, because they fail differently.

**Resume coding agents** — a pane that was running Claude Code, Codex, Copilot or another
recognised agent reopens *the same conversation*, keeping the flags it was started with.
This is not "run the command again": the agent is asked to resume, so the history is intact.
Which agents that works for is on the [Agents](agents.md) page. When Mullion cannot tell which
conversation a Claude Code pane had open, it starts Claude Code without one instead of guessing.

**Keep text you have not sent** — off by default. What you typed into an agent and did not send
is in its prompt again after a restart, a crash or a shutdown. It is not sent: you still press
Enter. The Terminal reads the prompt off the screen every two seconds, so the last moments
before a crash can be missing. It works for Claude Code, Cline, Codex, Copilot, Gemini, Kilo,
Kimi, Mastra Code, omp, OpenCode, pi and Qwen Code, in a pane of their own. For agents
inside shefrd, shefrd has a setting of its own. Not kept are pictures, and text in a prompt so full that it scrolls, of which
the last version that fitted comes back. The key is `keepUnsentText`.

> [!NOTE]
> Until you send it, the text is in a file beside your settings, readable by anything that runs
> as you. Turning the setting off removes those files.

**Resume session multiplexers** — a pane running shefrd, herdr, tmux, screen or zellij
reattaches to the session its server is still holding. The server outlived the Terminal, so
nothing was lost in the first place; this just reconnects to it.

**Also resume these programs** — comma-separated program names. Each is re-run exactly as it
was, with its original arguments. Use this for anything that is neither a known agent nor a
multiplexer: a watcher, a REPL, a log tail.

**Never resume these programs** — comma-separated, and it wins over everything above. This
is how you turn a whole category on and still leave one program out.

> [!WARNING]
> "Also resume these programs" re-runs a command line. That is safe for a watcher and
> unwise for anything that changes state when it starts — a migration, a deploy script, a
> one-shot command with side effects. The agent and multiplexer categories are different in
> kind: they reattach or resume rather than re-execute.

**When resuming sessions** chooses how much ceremony this gets: resume silently, resume
immediately and then say so, or ask first. It only applies when something is actually
eligible to be resumed, so with nothing to resume you are never prompted.

## Keeping programs running

Turn on **Keep running when the window is closed** for a profile, and its programs do not end with
their window. They go on when you close it, when you quit, and while Mullion is updated: a build,
a download or an agent finishes its work. When the window comes back, each of them is in its pane
again, with everything it printed in between. The setting is on the *Advanced* page of the profile,
and in the profile's part of `settings.json`:

```json
{ "keepRunning": true }
```

- It applies to tabs you open after turning it on.
- A crash of Mullion ends no program in any profile. See [After a crash](#after-a-crash).
- Closing the *tab* ends the program, like always. Closing the *window* does not.
- A program that finished on its own shows how it ended when you come back.
- Of what is printed without a window, the last 32 MB are kept.
- Signing out of Windows or restarting it ends every program. For those, *Resume programs* above
  is the way back.
- Not in windows opened as administrator.

**Running without a window**, on this page of the settings, lists the programs that are running
like this. **Open** shows one in a tab and **End** ends it. If nothing is restored when Terminal
starts, this is the way to get back to them.

A small program, `mullion-keeper.exe`, holds on to them. It starts with Mullion, uses no
processor time while the programs are quiet, and ends when neither Mullion nor one of them runs.

## After a crash

If Mullion crashes, your programs don't. It starts again by itself after a few seconds, with the
same windows, tabs and panes, and everything that ran in them has gone on all the time. That is so
in every profile, and whatever you chose for *When Terminal starts*.

- A note says that Mullion crashed. **Details** opens the [activity log](activity-log.md), which has
  the error, the build and where the crash dump is.
- After two crashes within a minute Mullion does not start by itself. The programs go on, and are
  back when you start it.
- A program that no window has taken back after 24 hours is ended, and the next start says so.
- Closing Mullion is no crash: a tab or window that you close ends its programs, unless the profile
  has **Keep running when the window is closed**.
- Text that scrolled off the screen shortly before the crash can be missing. What was on the screen
  is there.
- Windows opened as administrator don't start again by themselves, and their programs end.

The settings run in a process of their own. If they crash, your terminals don't notice. A note in
the window you opened them from has a button to open them again. With **Open settings in** set to a
tab or a dialog they run inside Mullion. If they have crashed it from there, they open in their own
process until the next update.

## Let your agent set this up

Paste this prompt into a coding agent that runs in the Terminal. It checks that the agent's
conversation can come back after a restart and, for Claude Code, turns on thumbnails of the
pictures it reads. It asks before it changes anything.

````markdown
## Set up my coding agent in Mullion

I run a coding agent in Mullion, a Windows terminal. Set up these two things. Step 3 is only
for Claude Code.

1. Find Mullion's `settings.json`. In the portable version it is `settings\settings.json`,
   in the folder that holds `mullion.exe`. If you find more than one, ask me which.
2. So that my agent's conversation can come back after a restart, check that
   `firstWindowPreference` is `persistedLayout` or `persistedLayoutAndContent`. If it is
   neither, use `persistedLayoutAndContent`. Check that `resumeAgents` is not `false`.
3. Only if I use Claude Code: to show thumbnails of the pictures it reads, add the lines
   below to the profile it runs in. `WT_PROFILE_ID` holds that profile's `guid`. If you
   cannot tell which profile it is, ask me. For any other agent, skip this step.

```json
"environment": {
  "CLAUDE_CODE_FORCE_TERMINAL_IMAGES": "1",
  "CLAUDE_CODE_IMAGE_THUMBNAILS": "1"
}
```

4. Show me every change and wait for my yes. Keep everything that is already there.
5. Copy `settings.json` to `settings.json.bak` beside it, then make the changes. Check that
   the file is still valid.
6. Tell me to open a new tab and start my agent there. Do not close or restart Mullion: this
   session may be running in it.
````

## Saving pane contents

Restoring what was on screen means writing each pane's scrollback to disk: all of it, however
long it is. A pane without new text since the last save is not written again. Up to 32,767 lines
the file is plain text, which Windows Terminal can restore too. A longer history is compressed,
and only Mullion can restore it.

Without **Save pane contents periodically**, scrollback is only written when the Terminal
closes normally — so a crash, a power cut, or End Task loses it. With it on, the Terminal
writes every *N* seconds; shorter loses less in a crash, longer writes less to disk.

**Mark where restored contents end** prints a line between what was saved and what comes
next: `[Restored · saved 28.12.2026 09:05]`. The time is when the contents were saved. Point
at the line to see how long ago the pane was saved and restored. It keeps those times when the
pane is saved again, so older lines still answer after another restart. It only shows its
times: there is nothing to open or copy. Turn it off and restored text runs straight into the
new prompt. The key is `showRestoredLine`, on by default.

**What saving has been costing** shows the last seven days of saves, oldest on the left, so
the trade-off is a number rather than a guess. If that looks expensive, lengthen the
interval before turning the feature off.

> [!NOTE]
> Saved scrollback is a file on disk containing whatever was on your screen. If a command
> printed a token or a password, it is in that file. Turn *Restore window layout and content*
> down to *Restore window layout* if that is not a trade you want to make.

## See also

- [Activity log](activity-log.md) — the other thing the Terminal records about what ran.
- [Provenance marks](fork-marks.md) — most of this page is specific to this Terminal.
