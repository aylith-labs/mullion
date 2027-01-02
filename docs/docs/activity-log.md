# Activity log

The activity log answers one question: **where did that come from?** A window you did not
open, a console that flashed and vanished, a process you found in Task Manager with the
Terminal as its parent — the log records every program this Terminal started and every
console program that was handed to it.

The **Activity** page is where you read it. There is also an activity pane, reachable from
the command palette, for the window that just surprised you and is still on screen; the page
is where you go looking when you remember the question later, because it is where the switch
that turns recording on already lives.

## What is recorded

For each event: the time, the program, its **full command line**, its working directory, and
what started it.

It also records what happens to your tabs: every pane, tab and window that opens or closes,
and **why**. A tab that vanished on its own has an answer: its process exited with code
`0xc000013a` and `closeOnExit` closed the pane, or a key binding closed it, or a script asked
the control pipe to.

| Event | When | What it says |
|---|---|---|
| `paneOpen` | A terminal pane is created | Who asked: a key binding, the command palette, the new-tab button, the control pipe, a restored layout, the command line, a handed-off console |
| `paneClose` | A pane's content is closed | The cause, the action that ran, the session, and whether its process was still connected |
| `tabClose`, `tabMove` | A tab leaves the tab strip | Closed, or moved to another window |
| `paneMove` | A pane moves to another window | Where it went |
| `windowClose` | A window asks to close | The cause, and every session that goes with it |
| `processExit` | The process a pane hosts ends | Its exit code, and whether the Terminal closed its console first |
| `layoutRestore` | A window starts from a saved layout: the previous session's, or a closed window opened again | Which saved layout, and how many tabs |
| `appStart`, `appExit` | The Terminal process starts, and ends | The sessions still open when it ended |
| `appCrash` | The first start after a crash, or the settings crashed | The error, the module it was in, the build, and the path of the crash dump if there is one |
| `settingsLeftOut` | The Settings could not show something | What was left out, and the error |

Each of these carries a `cause`, one word saying which path started it:

| Cause | Meaning |
|---|---|
| `keybinding` | A key binding (the chord is in `detail`) |
| `commandPalette`, `commandUi` | The command palette, or the suggestions or snippets UI |
| `closeButton`, `middleClick`, `tabMenu` | The tab's X, a middle click on the tab, the tab's context menu |
| `newTabButton`, `tabDrag` | The new-tab button or its menu; a tab dragged out to another window |
| `controlPipe` | A control pipe `run-action`; `caller` and `reason` are the client's |
| `closeOnExit` | The process ended and the profile's `closeOnExit` closed the pane |
| `exitedPaneKey` | A key pressed in a pane whose process had already exited |
| `windowClose`, `quit`, `slotPromotion` | The window's own close, the quit action, a build promotion |
| `restore`, `commandline`, `startupActions`, `handoff`, `moveContent`, `startup` | Why a window's first panes opened |
| `lastTabReplaced`, `paneContent`, `action`, `unknown` | A replacement tab, a non-terminal pane closing itself, an action dispatched from elsewhere, and a path nothing named |

`action` names the action that ran, as `settings.json` spells it (`closePane`). The
`sessionId` on a `paneOpen`, `paneClose` or `processExit` row is the same `WT_SESSION` its
shell saw and the same id on its `profileLaunch` row, so one search finds a pane's whole life.

What other programs ask Mullion for is recorded too, as `controlPipe`: to read a tab, type in one,
run an action or bring one to the front. The row has the program, its reason, who started it if the
program says so, and whether it was allowed or refused.

> [!WARNING]
> Command lines are recorded in full. An argument containing a password, a token or an API
> key is written to that file in plain text. The log lives beside your settings, readable by
> your Windows account. If you routinely pass secrets on a command line, leave this off.

## Reading the page

The filter box narrows the list by any of the recorded text — a program name, a folder, a
fragment of a command line. The refresh button re-reads the file, because the page takes a
snapshot when you open it rather than following the log live.

Choose **Outside control** as the event type for the requests of other programs. Each one says
whether it was **Allowed** or **Refused**, and why: by you, because nobody answered, or because
of a setting. Press a row for the program's reason, the whole text and who started it.

The page shows the most recent couple of hundred entries, which is more than fits on a
screen and enough for "what just happened". For a full trawl through a large log, open the
file itself.

## The file

`activity.jsonl`, beside your `settings.json`. One JSON object per line, which is what makes
it greppable and trivially machine-readable:

```
%LOCALAPPDATA%\Packages\<package family>\LocalState\activity.jsonl
```

The page prints the exact path under *Log file*. Each installed version of the Terminal
keeps its own, because each has its own settings folder.

**Maximum log size** bounds it: when `activity.jsonl` passes the limit it is renamed to
`activity.1.jsonl` and a new one is started. One previous file is kept, so the most you ever
hold is roughly twice the limit.

## Resource use

The **Resource use** tab answers a different question: what does the Terminal itself cost
when nothing is happening? Once a minute it records its own CPU time, by thread, along with
its memory and how much your tabs printed. The table keeps **quiet** minutes, when all tabs
together printed under 1 KB, apart from the rest, because a spinner in one tab makes the
Terminal draw and would hide the idle figure.

Programs running inside your tabs are not counted. The measurements go to
`resources.jsonl`, beside `activity.jsonl`, and stop when the activity log is off. The file
is capped at 2 MB, with one previous file kept.

## Why it defaults to on

A terminal that launches things on your behalf — a default-terminal handoff, a shell
integration, a script someone sent you — is exactly where an unexplained process comes from,
and nothing else in Windows tells you which terminal started what. The log is cheap: a line
per launch, capped, and never sent anywhere.

Turning it off stops recording immediately and leaves the existing file alone. An empty page
with recording off says so, rather than looking like "nothing has happened".

## See also

- [Session restore](session-restore.md) — the programs the Terminal starts *for* you when it
  comes back.
