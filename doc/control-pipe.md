# The control pipe

A local, addressable, byte-exact control channel into a running Windows Terminal. It exists so that
another process on the same machine can do the things that every other major terminal already
allows, and that Windows Terminal had no way to do at all:

- **enumerate** the panes of every window in the process,
- **read** what is on a pane's screen,
- **write** text into a specific pane's connection,
- **focus** a specific pane: select its tab, focus it, and bring its window forward,
- **run an action** in a specific pane, any action `settings.json` can bind to a key, without
  pressing that key,
- **hover a cell** of a specific pane, to see what a link there shows, without moving the mouse.

This is a fork-only feature. Upstream has refused `wt send-input` twice ([microsoft/terminal#9368](https://github.com/microsoft/terminal/issues/9368),
[PR #20106](https://github.com/microsoft/terminal/issues/20106)) over the injection risk, and the automation surface they *are* building
([PR #20461](https://github.com/microsoft/terminal/issues/20461), `wtcli` over COM) deliberately leaves input out. See [Relationship to
upstream](#relationship-to-upstream).

## Why not the alternatives

The thing this replaces is UI Automation plus `System.Windows.Forms.SendKeys`, and it replaces it
because that approach is broken in two ways that cannot be fixed from outside the process:

- **It corrupts text.** Synthesised keystrokes go through the message queue, interleave with the
  user's own typing and with the shell's own reads. A real capture: `/rename my-session` arrived as
  `//rreenn/ramemnea mne`. `SendKeys` additionally assigns meaning to `+ ^ % ~ ( ) { } [ ]`, so
  anything containing them needs escaping that the sender has to get exactly right.
- **It can only reach the foreground window, and only a whole window.** There is no way to say
  *which pane*. With any split on screen the write lands somewhere unpredictable.

The pipe fixes both by construction: text goes to the connection, not the keyboard, and every
operation names a pane.

## Turning it on and off

The `controlPipe` global setting, **default `true` in this fork**:

```jsonc
{
    "controlPipe": false   // no pipe is created; an existing one is torn down
}
```

It is re-read on every settings reload, so flipping it takes effect without restarting the Terminal.
With it off, the pipe does not exist and a client sees nothing to connect to.

`experimental.controlPipeAsks`, **default `true`**, makes Mullion ask before a program may type, run
an action or bring a tab to the front. See [Asking first](#asking-first). Settings → Outside control
has both switches' everyday side: whether programs may connect at all, what they are asked about, and
which ones have an answer already. With asking off, every program that runs as you may do all of it.

## Connecting

```
\\.\pipe\wt-control-<pid>
```

One pipe per Terminal process, `<pid>` being that process's id. A client enumerates
`\\.\pipe\wt-control-*` and talks to each one it finds, so several Terminals — stable, preview, a
dev build, an elevated one — coexist with no coordination between them.

The pipe is created with an explicit DACL granting **the current user's SID and nothing else**
(`D:P(A;;GA;;;<sid>)`), and with `PIPE_REJECT_REMOTE_CLIENTS`. The first instance is created with
`FILE_FLAG_FIRST_PIPE_INSTANCE`, so a name someone else already owns fails loudly rather than
quietly making us a second instance of somebody else's pipe. Up to 4 clients are served at once. A
request that waits for a person doesn't count: its place goes to the next client.

## Wire format

UTF-8, newline-delimited JSON. One request object per line, one response object per line, in order.
The server keeps reading until the client disconnects, so a client may send many requests on one
connection or open one per request. A line over 1 MiB is rejected.

Every response carries `"ok"`. On failure:

```json
{"ok":false,"error":"<code>"}
```

| Code | Meaning |
|---|---|
| `bad-request` | Not JSON, not an object, unknown `op`, a malformed pane id, a field of the wrong type, or an over-long line. |
| `no-such-pane` | The window/tab/pane triple (or, for `focus-pane` and `run-action`, the session id) doesn't name a live terminal pane in this process. |
| `needle-gone` | `requireContains` was not on the pane's screen. **Nothing was written**, and for `run-action` nothing was done. |
| `disconnected` | The pane's connection has already closed. **Nothing was written.** |
| `missing-reason` | The request had no `reason` or no `caller` (see below). **Nothing was done**; the response also carries a `message` saying what to add. |
| `bad-action` | `run-action` only: the `action` is a name or an object, but the settings model does not read it as an action (an unknown name, `"unbound"`, arguments its parser refuses). **Nothing was done**, not even the focus move. |
| `action-not-allowed` | `run-action` only: an action the pipe refuses to run - see [the list](#refused-actions). **Nothing was done**, not even the focus move. |
| `no-such-cell` | `hover-cell` only: the row or the column is outside what the pane shows. **Nothing was hovered.** |
| `not-visible` | `hover-cell` only: the pane is not on screen, because its window is minimised or hidden, another tab is selected, or another pane is zoomed. **Nothing was hovered.** |
| `action-failed` | `run-action` only: the action threw while it ran. Unlike the codes above, **it may have done part of its work**; the pane was already focused. |
| `denied` | A person said no, this time, or the text or the action is too long to be asked about. **Nothing was done.** |
| `blocked` | This program, or this kind of request, is blocked. **Nothing was done**, and asking again gives the same answer. |
| `no-answer` | Nobody answered in time, or nobody is at the PC. **Nothing was done.** |
| `busy` | Too many requests are waiting for an answer already. **Nothing was done.** |
| `changed` | `run-action` only: each of the 3 times it was allowed, it would by then have closed other panes or ended other programs than the question said. **Nothing was done.** Look again before you send it again. |

The last five are new in protocol version 3 and only come when Mullion [asks first](#asking-first).
They carry a `message` in plain words, to show rather than to compare.

Unknown members in a request are ignored, so adding a field later doesn't break an existing client.

### Every request says why, and who is asking

Every request - `ping` included - must carry two strings, or it is refused with `missing-reason`
before anything is done for it (protocol version 2):

| Field | What to put in it |
|---|---|
| `reason` | Why this request is being sent, in words a person reading the Activity log would understand: `"find which terminal hosts session 6f1a... to label it on the dashboard"`, not `"lookup"`. |
| `caller` | The program and code path sending it, with its pid, specific enough to find the code: `"stith-server host-terminal.ts identifyTerminalProduct (pid 1939269, WSL Ubuntu)"`. |

This is required rather than inferred because the server can only see the process on its end of
the pipe, and for anything in WSL that is a throwaway `powershell.exe` whose parent is
`wslhost.exe` - the same two names for every WSL client on the machine. The Windows side records
the whole parent chain it can see (`ancestry`, under [Recording](#recording)); past `wslhost.exe`,
only the client can say who it is. A `reason` is capped at 2,000 characters and a `caller` at 300.
The examples below leave them out for brevity; a real request has them:

```json
{"op":"list-panes","reason":"find the pane showing session 6f1a... to rename it","caller":"stith-server live-rename.ts (pid 4242)"}
```

### Who started it

`caller` is the program that sends a request. Who made it do so is often somebody else: you pressed a
button, or one of several agent sessions wants something. A request can say that in `origin` (protocol
version 4). No request needs one; without it the question says "Doesn’t say who started it".

```json
{"op":"focus-pane","session":"{6f1a2b3c-....}","reason":"...","caller":"deck-server focus.ts (pid 4242)",
 "origin":{"by":"person","where":"Focus on the Sessions page"}}
{"op":"send-input","pane":"1.0.3","text":"npm test","reason":"...","caller":"mullion-pipe (pid 4242)",
 "origin":{"by":"agent","app":"Claude Code","name":"Check the staging login","folder":"~/projects/shop",
           "session":"0b7d2c14-....","url":"stith://focus/6f1a2b3c-...."}}
```

| Member | What it is | At most |
|---|---|---|
| `by` | `person`, `agent`, `schedule` or `program` (by itself). Without one of these the whole `origin` is ignored. | |
| `app` | The agent program: "Claude Code". | 40 |
| `name` | The session, the job or the thing, by the name its user knows. | 120 |
| `where` | For a person: what was pressed, and where. | 80 |
| `folder` | The folder it works in, with `~` for the home folder. | 260 |
| `session` | `WT_SESSION` of the Mullion tab it came from. | |
| `url` | A link to it, `https://` or `stith://`. | 300 |

All of them are strings and none has to be there but `by`. A member that is unknown or of another type is
ignored, and `origin` never makes a request fail. The texts are cleaned like `caller`, keys in them are taken out, and
what is too long is cut. A link is never cut or mended: one that is too long, has another scheme, a name
before the host (`user@`) or a character that doesn't belong into an address is left out. In a `stith` link that is everything but letters,
digits and `-._~:/?#=+%`.

**It is a claim, like the reason, and nothing is decided by it**: not who a program is, not which answer or
key is for it, not whether two requests are the same one, and not whether anybody is asked. It is shown
and recorded.

- The last line of the reason says it: "**You** pressed Focus on the Sessions page", "Started by **Check the
  staging login** in ~/projects/shop".
- An agent that Windows can't confirm is called by its `app` in the question, in quotes. The name from `caller` is then
  under Details, as "Sent with", and blocking still goes by that one. A program that Windows confirms, or
  one with a key, keeps its name.
- Its mark is the one of the agent when `app` or the `caller` names one Mullion knows, such as Claude Code or Codex.
  The program that Windows confirms, such as PowerShell, is then the small icon in its corner.
- The name is a link if it leads somewhere: to the tab with `session`, if this Mullion has it, or else to
  `url`, if Windows knows a program for it. Nothing is opened before somebody presses it. Whoever answers a `stith` link comes back
  and asks for a tab, so for 10 seconds after such a press one `focus-pane` needs no question. It is recorded as allowed by `link`. A
  block still counts, and a program that Windows can't say enough about is asked about all the same.

`mullion-pipe` fills it in by itself when Claude Code or Codex runs it.

### ping

```json
{"op":"ping"}
{"ok":true,"version":4,"asks":false,"pid":24680,"windows":[1,2],"skill":"send {\"op\":\"skill\"} for the agent skill that drives this pipe; skip it if you already have the mullion skill"}
```

`asks` says whether a request may have to wait for a person. `skill` is how an agent that has never seen this pipe finds out how to drive it; see
[skill](#skill-and-install-skill).

### list-panes

```json
{"op":"list-panes"}
{"op":"list-panes","containing":"6f1a2b3c-...."}
```

```json
{"ok":true,"panes":[
  {"id":"1.0.3","window":1,"tab":0,"pane":3,"title":"stith - bash",
   "focused":true,"windowFocused":false,"alive":true,"pid":12345,"process":"wsl.exe",
   "session":"{6f1a2b3c-....}"}
]}
```

- `id` is `"<window>.<tabIndex>.<paneId>"` and is what the other ops take. `window` is the
  Terminal window id (the one `wt -w` uses), `tab` is a positional index, `pane` is the pane's id
  within its tab.
- `containing` filters to panes whose current screen contains that literal string. The match happens
  inside the app against the pane's own buffer, and **no pane text is returned**, because this is
  the call a polling client makes every few seconds.
- `focused` — this pane has focus within its tab *and* its tab is the active tab.
  `windowFocused` — that window is the OS foreground window. Neither is a precondition for anything;
  they are reporting only.
- `alive` — the pane's process is still running. A pane whose shell has exited stays listed, because
  its last screen is usually the thing you wanted; it just reports `false`, and `pid` drops to 0 with
  an empty `process`. It is the same test `send-input` applies, so a client that filters on this and
  one that writes blindly and reads back `disconnected` can never disagree about a pane.
- `session` is the connection's session id, the same GUID the shell sees in `WT_SESSION`. It is an
  addition to the original contract, and a client is free to ignore it. `focus-pane` accepts it as
  the pane's address.
- `status` is there when the pane's program has said what it is doing with `OSC 7501`, and holds what
  it said: `state` (`idle`, `working`, `blocked`, `done` or `error`), and when they are known
  `detail` (why, such as `scheduled` or `permission`), `until` (milliseconds since 1970), `count`,
  `progress` (0 to 100), `app` and `message`:
  `"status":{"state":"idle","detail":"scheduled","until":1796901900000,"app":"claude-code"}`. A
  `detail` that isn't in the [list](../docs/docs/agents.md) is passed on as the program wrote it.

### capture-pane

```json
{"op":"capture-pane","pane":"1.0.3","lines":80}
{"ok":true,"text":"line one\nline two\n..."}
```

Returns the last `lines` rows ending at **the last row that has anything on it**; omit `lines` for
the whole viewport. Only a `lines` larger than the screen reaches up into the scrollback to make up
the count. Rows come back the way they are laid out on screen — one output line per buffer row,
**wrapping included** — with trailing whitespace trimmed per row and rows joined with `\n`. No escape
sequences. A pane that genuinely shows nothing returns `""`.

"Viewport" here means the live screen, the way `tmux capture-pane` does: it deliberately does *not*
follow where the user has scrolled to, because otherwise scrolling the pane with the mouse would
silently change what a client reads.

**Anchoring on the last written row rather than on the bottom of the screen is load bearing**, and
getting it wrong is subtle enough to be worth recording. A shell that has printed four lines into a
thirty-row pane leaves twenty-six blank rows underneath. Counting `lines` rows *up from the bottom of
the viewport* lands entirely inside that blank region, and the per-row trimming then reduces the
whole capture to `""`. The result is a read path that looks correct whenever a pane is full — a
full-screen TUI captures perfectly — and returns nothing for an ordinary shell prompt. Since an empty
capture reads as "cannot tell", a client deciding whether it is safe to type would simply never type,
silently, and indistinguishably from "no pane matched".

### send-input

```json
{"op":"send-input","pane":"1.0.3","text":"/rename my session","requireContains":"6f1a2b3c-...."}
{"ok":true}
```

Writes `text` into that pane's connection, **verbatim**: exactly those characters, nothing added,
nothing escaped, no trailing newline, no bracketed-paste wrapper. This is the same
`TermControl::SendInput` the `sendInput` action uses.

`requireContains` is optional and should not be treated as such. It re-checks that the pane's screen
still contains that literal string, atomically with the write, on the same trip to the UI thread. If
it doesn't, **nothing is written** and the answer is `needle-gone`. That is the guard that makes a
wrong-pane injection impossible even if tabs are reordered or a pane is closed between the client's
`list-panes` and its `send-input`, and the failure it prevents — a command typed into somebody else's
shell — is the worst thing this feature could do.

To submit a command, send **two** calls: the text, then `"\r"` on its own. They are never combined,
buffered or coalesced. A single write containing both is read by some TUIs (Claude Code among them)
as a bulk paste, and never submits.

### focus-pane

```json
{"op":"focus-pane","session":"{6f1a2b3c-....}"}
{"op":"focus-pane","pane":"1.0.3"}
{"ok":true,"id":"1.0.3"}
```

Selects the pane's tab, focuses the pane within it, and summons its window to the front — restoring
it if minimised, on the monitor it is already on, the same summon a toast click performs. Name the
pane **exactly one** way: `session` (the `WT_SESSION` GUID, braced or bare, any case) or `pane`.
Both, or neither, is `bad-request`. A tab zoomed onto a different pane is unzoomed first; a tab zoomed
onto the target keeps its zoom.

The success response carries `id`, the address the pane resolved to, so a client that asked by
session learns it without a second `list-panes`.

`no-such-pane` means **this process** has no pane with that session. Every Terminal process has its
own pipe, so a client looking for a session asks each `wt-control-*` pipe in turn and stops at the
first `ok`.

### run-action

```json
{"op":"run-action","pane":"1.0.3","requireContains":"PS C:\\demo>","action":"clearBuffer"}
{"op":"run-action","pane":"1.0.3","requireContains":"PS C:\\demo>","action":{"action":"scrollUp","rowsToScroll":10}}
{"op":"run-action","session":"{6f1a2b3c-....}","requireContains":"$ ","action":{"action":"commandPalette","launchMode":"commandLine"}}
{"op":"run-action","pane":"1.0.3","requireContains":"$ ","action":{"action":"openSettings","target":"settingsUITab"}}
{"ok":true,"id":"1.0.3","handled":true}
```

Runs one action in that pane as if its key binding had been pressed. `action` is exactly what
`settings.json` puts under `"command"`: the name on its own, or an object with `"action"` and its
arguments. It is read by the settings model's own action parser (`ActionAndArgs::Deserialize`), so
the vocabulary is the settings file's, every action and every argument, and anything the settings
file would not accept is refused the same way. A name or an object that does not come out as an
action is `bad-action`; an `action` that is not a string or an object at all is `bad-request`.

Name the pane **exactly one** way, as for `focus-pane`: `pane` or `session`. The response's `id` is
the address it resolved to.

**`requireContains` is required here**, and must be non-empty; a request without it is
`bad-request`. It is the same guard as `send-input`'s, for the same reason, only more so: a
`window.tab.pane` address goes stale the moment a tab closes or moves, and `closePane`,
`closeTab`, `clearBuffer`, `restartConnection` or a `sendInput` action aimed at the wrong pane is
somebody else's shell closed, wiped or typed into. It is checked against the pane's screen first,
on the same trip to the UI thread as everything else; if the text is not there the answer is
`needle-gone` and **nothing is done**, not even the focus move. Unlike `send-input`, a pane whose
process has exited is still a valid target — `restartConnection` exists for exactly that pane.

A key binding acts on the focused tab and its active pane, so the target is made that next —
inside the window only. The pane's tab is selected and the pane made active within it (a tab zoomed
onto another pane is unzoomed), each step skipped when it is already so. **The window is not
raised, restored or activated**; there is no summon, unlike `focus-pane`. Then the action goes
through the window's normal dispatch, the same one a key binding uses.

`sendInput` on its own is the exception: it is done like `send-input`, so no tab is selected. Nothing
the pipe types goes to more than one pane, even where typing is broadcast to all panes of a tab. In a
popped-out window, `newTab` and `openSettings` go to the window it came from, which isn't raised.

`handled` is the dispatcher's answer: `false` is an action that parsed but that nothing took here
(`copy` with no selection, say), which is not an error. `globalSummon` and `quakeMode` always
answer `handled:false`: they are hotkeys the window manager registers, and their in-window handlers
decline on purpose, so over the pipe they do nothing. An action that opens UI — the command palette,
a dialog, the settings tab — returns as soon as the UI is up; it does not wait for it to close. An
action that throws while it runs is `action-failed`, never `handled:false`.

An action that opens a terminal pane in the window — `newTab`, `splitPane` — also answers `opened`,
the new pane's address and its connection session (the `WT_SESSION` its shell sees):

```json
{"op":"run-action","pane":"1.0.0","requireContains":"$ ","action":{"action":"newTab","commandline":"wsl.exe -d Ubuntu -- shefrd"}}
{"ok":true,"id":"1.0.0","handled":true,"opened":{"id":"1.3.0","session":"{6f1a2b3c-....}"}}
```

That is what a launcher needs to follow what it started rather than guess at it: `list-panes` reports
that session `alive:false` once its process exits, and `capture-pane` then shows why (a `wsl.exe -d`
naming a distribution that does not exist exits at once with its error on screen). The pane is the
one whose session was not there before the action ran; an action that opened none has no `opened`.

#### Refused actions

These are answered `action-not-allowed` with nothing done. The list lives in `IsRefusedOverPipe` in
`TerminalPage.ControlPipe.cpp`, with the reason for each entry beside it.

When Mullion [asks first](#asking-first), the actions inside `multipleActions` and `wt` are held to
the same list, and so is every argument: `OutsideControlActionTable.h` names each action with the
arguments it may have, and what isn't in there is refused. An argument Mullion doesn't know is
refused too, instead of ignored. A `multipleActions` is for steps that stay where they are: it types
nothing and closes nothing, and a step that changes the focus, the tab or the pane can only be the last. A test reads the settings model's sources and fails for an action
or an argument the table doesn't name, so a new one is refused until somebody has decided. With
asking off, only the outer action is looked at, so a refused action gets through inside one of those
two.

| Action | Why |
|---|---|
| `openSystemMenu` | `TrackPopupMenu` runs a nested modal message loop inside the pipe's `SendMessage`, so the pipe would re-enter itself under the menu. |
| `paste` | Types what is on the clipboard at that moment. Any program can put something there, so nobody could say what they allow. `send-input` says what it types. |
| `newTab`, `splitPane` with `resumeCommand`, `sessionId` or `__content`, and with `appendCommandLine` when it asks | They type a command into the new shell, or bring back something only Mullion knows of. |
| `newTab`, `splitPane` with the type `browser` or `viewer`, or with `url` or `path` when it asks | Opens a web page, which may be one where the user is signed in, or a file in a viewer. Only a person opens one. |
| `newWindow`, `openWorkspace`, `popOutPane` | Open a new window. |
| `quit` | Ends what runs in every window, and a request is about one pane. |
| In `multipleActions` (when it asks): `sendInput`, `exportBuffer`, `restoreLastClosed`, and everything that closes or restarts a pane or moves tabs to shefrd | A question is about one text, or about what would end in one place. Send it as a request of its own. |
| In `multipleActions` (when it asks): any step behind one that changes the focus, the tab or the pane | It would act somewhere else than the question says. An action Mullion has no place for in a list counts as one that does. |
| `globalSummon`, `quakeMode` (when it asks) | Bring a window to the front or hide it. |
| `renameWindow` to `_quake` | A window with that name drops down over the others. |
| `restoreLastClosed` when the window has no closed tab or pane to bring back | Opens the last closed window. |
| `restoreLastClosed` when that was a web page or a file in a viewer | Only a person opens one. |
| `moveTab`, `movePane`, `moveTabGroup` with a `window` | Move to another or a new window, which opens or raises it. Moving within the window is allowed. |
| `openSettings` with a file target (`settingsFile`, `defaultsFile`, `allFiles`, `directory`) | Opens an external editor or Explorer. `settingsUITab` is always allowed; `settingsUI` only if `settingsUIHost` is `"tab"` or `"dialog"`, because by default it opens a window. |
| `searchWeb`, `openCWD` | Hand a URL or folder to the shell, which opens a browser or Explorer in front of the user. |
| `exportBuffer` without a `path` | Shows a file picker, a modal dialog. With a `path` it writes the file and returns. |
| `newTab` or `splitPane` that would elevate | An `elevate` argument, or a profile with `elevate` set: a UAC prompt and a new elevated window. A duplicating `splitPane` copies the focused pane and is allowed. |
| `saveSnippet` | Writes `settings.json`. The pipe does not change settings. |
| `openOutsideControl` | Puts the keyboard on the question. Only the person may do that, or a program could aim the next key press at it. |
| `breakIntoDebugger` | `DebugBreak` with no debugger attached takes the whole process down. |

`run-action` is the in-window counterpart of upstream's [microsoft/terminal#9994](https://github.com/microsoft/terminal/issues/9994) ("Allow for
ExecuteCommandline actions to be called straight from the commandline", tracked in [#4632](https://github.com/microsoft/terminal/issues/4632)), which
asks for the same reach from `wt.exe`. Nothing upstream runs an arbitrary action against a running
window.

### hover-cell

```json
{"op":"hover-cell","pane":"1.0.3","row":4,"column":12}
{"ok":true,"id":"1.0.3","kind":"line","link":"https://example.com/a","bounds":{"left":412,"top":188,"width":420,"height":36}}
{"op":"hover-cell","pane":"1.0.3","leave":true}
{"ok":true,"id":"1.0.3","kind":"none","link":""}
```

Does what the pointer resting on that cell does, and says what came of it. It is there so that link
cards can be tried and captured while someone is using the mouse. The window can be behind others
and does not need focus. Nothing is focused, selected or raised, and **no link is followed**.

| Field | |
|---|---|
| `row`, `column` | The cell, counted from 0 at the top left of what the pane shows, wherever it is scrolled to. This is the grid on screen, not a line in the scrollback. |
| `dwellMs` | How long to wait before looking at what is shown: 0 to 10000, 1000 when it is left out. The delay before a card opens (`hyperlink.tooltipShowDelay`) runs in this time, so a shorter wait answers `none`. |
| `leave` | `true` ends the hover, as the pointer leaving the pane does. It takes no `row` or `column`. It also works in a pane that is not on screen. |
| `requireContains` | Optional, the same guard as `send-input`'s: `needle-gone` if the pane no longer shows this text. |

The answer describes the moment after the wait:

- `kind` is `line` or `card` for a link's card, folded and unfolded; `tooltip` for the tip on a
  restored line; `pane` when links open in a preview pane instead of a card; `none` for nothing.
- `link` is the link under the cell as the pane has it, also when nothing is shown for it. It is empty
  when there is no link.
- `bounds` is where it is, in physical pixels of the whole desktop. It is left out for `none`. A
  capture of the screen at that place shows whatever window is in front; capture the window instead.

The hover stays until `leave`, another `hover-cell` in that pane, or the real mouse moving in the
pane. Hovering the same cell again changes nothing, as with a mouse that has not moved, so send
`leave` first to see a card open again. The preview is fetched as for any hover, and with a pane as the
preferred place for previews, hovering opens that pane.

It joins the pointer's path where a position has become a cell (`TermControl::HoverCell`), so the link,
its rule, the delay and the card come from the same code. Two things need the real mouse:

- **What moving the mouse does besides hovering.** A program that asked for the mouse is not told of a
  move, no selection is dragged, and focus does not follow.
- **The pointer on the card itself.** It is what keeps a card open after the link is left, lights its
  buttons and shows their tips. There is no way to do this without a pointer. If the real mouse is on a
  card in that pane, that card stays and the hover is ignored, as it is for the mouse.

### skill and install-skill

Mullion carries an agent skill for this pipe: `skills/mullion` in the repo, `Skills\mullion`
beside the binaries once packaged. It is a `SKILL.md` that says when and how an agent should use
the pipe, and `scripts/mullion-pipe.ps1` (Windows PowerShell 5.1 or 7) plus `scripts/mullion-pipe`
(bash, for WSL, which hands each request to `powershell.exe`).

```json
{"op":"skill","reason":"…","caller":"…"}
{"ok":true,"name":"mullion","text":"---\nname: mullion\n…"}

{"op":"install-skill","reason":"…","caller":"…"}
{"ok":true,"installed":[{"path":"C:\\Users\\me\\.claude\\skills\\mullion"},{"path":"\\\\wsl.localhost\\Ubuntu\\home\\me\\.claude\\skills\\mullion"}],"skipped":[{"path":"\\\\wsl.localhost\\Ubuntu\\home\\me\\.claude-profiles\\api\\skills\\mullion","why":"skills folder is a link to another folder"}]}
```

`skill` answers with `SKILL.md` exactly as the package carries it. `install-skill` copies the
whole folder into every Claude Code config folder it finds and reads each copy back:

- `~\.claude\skills\mullion` in the Windows profile, and in each WSL distribution's default user's
  home, reached over `\\wsl.localhost`. A home counts only if it has a `.claude` folder.
- `<profile>\skills\mullion` for every folder in `.claude-profiles` beside it, and
  `%CLAUDE_CONFIG_DIR%\skills\mullion` when Mullion's environment sets that.

An existing `mullion` folder is replaced, not merged, so a file an older version shipped does not
survive. A `skills` folder that is a link to another folder is skipped (it is nearly always a link
to one installed anyway), and so is a `mullion` that is itself a link. A folder that could not be
written is listed under `skipped` with why; the request still answers `ok`. Without the packaged
files, as in a build run from an unpackaged layout, both ops answer `skill-missing`.

Both are served on the pipe thread, with no window involved, so a slow share never holds up the
UI. Reaching a WSL home starts that distribution if it was stopped; that is acceptable for an
install that was asked for, and nothing else here does it. Docker Desktop's distributions are
skipped. Nothing installs the skill on its own: only this request does. Run it again after
updating Mullion.

## Guarantees

- **No key synthesis.** Nothing goes through `SendInput`, `keybd_event`, `SendKeys` or the message
  queue. Text goes to the connection.
- **No focus involvement, except in `focus-pane` and `run-action`.** `list-panes`, `capture-pane`,
  `send-input` and `hover-cell` never call `SetForegroundWindow`, activate a window, switch a tab or call
  `Focus()`. They work with the target window minimised, on another virtual desktop, and with the
  pane in a background tab, and the user's focus is exactly where it was before the call.
  `hover-cell` is the exception to that reach: it shows something, so the pane has to be on screen,
  and it answers `not-visible` rather than bringing it there.
- **Only `list-panes` and `capture-pane` are read-only.** `hover-cell` is not: it changes what is on
  screen in front of the user, can send a request to the service behind a link, and can open the
  preview pane.
  `focus-pane` is the one op whose whole job is to move focus, and it moves it only when asked.
  `run-action` moves it only inside the target window — tab and pane — and never summons or
  activates that window; what the action itself does with focus is the action's business.
- **No UI-thread blocking.** Accept, read, parse, serialise and process-name lookups all happen on
  the pipe threads. Only the pane touch is marshalled to the UI thread, and a stuck or dead client
  blocks nothing but its own thread.
- **Byte-exact.** UTF-8 in, the same characters out (UTF-16 inside the app). Emoji and non-ASCII
  survive.
- **Clean lifetime.** The pipe comes up with the process and goes away with it. Turning the setting
  off cancels the in-flight I/O and joins the threads; a client dying mid-request is ordinary.

## Asking first

Unless `experimental.controlPipeAsks` is off, a request goes through these in order, and the first that
applies decides:

1. It is valid, with a `reason` and a `caller`.
2. It is longer than a question can show: `denied`, whoever sends it and whatever is allowed. What was
   not read to the end can't be said to be one thing or another.
3. The program is blocked: `blocked`.
4. Its action is one of the [refused](#refused-actions): `action-not-allowed`. If 6 or 7 say no to it as
   well, that is the answer.
5. Everything is allowed for an hour: it is done.
6. There is a saved answer for this program and this kind of request: that one.
7. The setting for the kind says allow or block: that.
   Next come a tab that [is in front already](#a-tab-that-is-in-front-already), "Allow next time" and a
   [link](#who-started-it) somebody has just followed.
8. It would fail anyway (the pane is gone): that error, and nobody is asked.
9. Nobody is at the PC (no input for 5 minutes, or it is locked): `no-answer` at once.
10. A person is asked. No answer within 60 seconds (30 to 300) is `no-answer`.

The first four need no window, so a program that is blocked or sends too much doesn't slow one down.
Windows are told about what was only added to the list once a second at most.

| Request | Kind | Unless changed |
|---|---|---|
| `list-panes`, `capture-pane`, `hover-cell` | See and read tabs | allow |
| `send-input`, `run-action` with `sendInput` | Type in a tab | ask |
| `run-action` with any other action, `install-skill` | Run actions, close tabs | ask |
| `focus-pane` | Bring a tab to the front | ask |
| `ping`, `skill` | none | never asked about |

`run-action` selects the tab it acts in, within its window, whatever is set for `focus-pane`, except
when it only types. `toggleAlwaysOnTop`, `toggleFullscreen`, `setFullScreen`, `setMaximized`, `toggleFocusMode` and
`setFocusMode` can put the window above others, so they need a yes to both kinds: running an action and
bringing a tab to the front. "Always" for an action means that action with exactly those arguments,
because `newTab` with a command line is not `newTab`.

An action that closes panes or restarts one can only be allowed once, or refused: what it would end the
next time, nobody has seen. That is so for `closePane`, `closeOtherPanes`, `closeTab`, `closeOtherTabs`,
`closeTabsAfter`, `closeTabGroup`, `closeWindow`, `restartConnection` and the two that move tabs to shefrd.
Who may run any action (a setting for the kind or for the program) may do these too.

The question names an action with every argument it was sent, each with its whole value. In a value,
`"` and `\` have a `\` before them, and what has no picture is named between ⟨ and ⟩. What the
list can't show whole can't be allowed for later: an action of more than 1,000 characters or 20
steps is `denied` without a question, and a longer text in the list has no "Allow next time". An
action that closes panes also names the programs running in them, those in a popped-out window that
belongs to one of them included. A scratchpad has no program, so it isn't named.

After a yes the pane is found again by a number that only Mullion gives and gives once, so a tab that
moved meanwhile is still the right one, and `requireContains` is checked again. A session isn't enough,
because whoever starts a pane can choose it: a request that names a session two panes have gets
`no-such-pane`. An action that closes panes is only done if the tabs, the panes and the programs in them
are still those the question named. If they aren't, nothing is done and the person is asked again, with
what would end now. "Next time" is for the same tabs, panes and programs too.

Requests of one program that arrive while its question is open join it. A yes covers those that a card
has shown in one place for 700 ms, and nothing else. A request that joins at the last moment stays open,
and so does one that moved up because another before it went away. Nothing can be allowed that no card
has shown. A no is possible at once and covers all of them. A request of another process that gives the
same name is marked as one, and an answer for longer than once doesn't cover it. The `"\r"` that follows
an allowed text within 10 seconds, to the same pane, is covered by that answer, unless the text ended
with an Enter itself.

#### A tab that is in front already

`focus-pane` for the pane somebody works in, the active one of the selected tab of the window in the
foreground, would change nothing. So nobody is asked: it is `ok` at once, recorded as allowed by
`inFront`, and nothing is done for it. It counts for no saved answer and gives no key. If somebody goes to
the tab while its question is open, that ends the same way, whichever pane is active there, and the card
closes. For another pane of the tab they are in already, the question stays until they go to that pane.

A block comes first. And a program that would be asked, or refused, if it wanted to read tabs is asked here
too, since the answer would tell it what is in front.

At most 8 requests of one program wait, and 20 in all; one more is `busy`. A text of more than
16,384 characters is `denied` without a question, since nobody would read it, and so is a
`requireContains` or `containing` of that length. `needle-gone` is
answered early only to a program that may read that tab; others are asked first, or the error would
tell them what is on the screen.

A question that nobody answers in time says "Refused" for a moment before it closes, and a number on the
badge counts these. From there and from the list the same request can be allowed the next time it comes,
once and until midnight. That is offered for everything nobody said no to: no answer in time, nobody at the PC, or a
program that stopped waiting.

**For a client:** wait for the answer as long as it takes, at least 60 seconds. Hanging up closes the
question. Don't repeat a request that was `denied`.

### What the person sees

The question hangs under a badge in the tab row of one window: the one in front, or else the one
with the tab it is about. From the top: the program and what it wants, the reason in a frame of its own that says
whose words they are, with [who started it](#who-started-it) as its last line, the tab, the whole text or action,
the answers, and how long is left. Other programs that wait are listed below it.

Nothing in it is cut off. A text or an action that needs more room scrolls, and a line under it says
that there is more. A program Windows can't confirm says so and can only be allowed once, and a
request of another process that gives the same name is marked: any yes allows that one only this once.

It never takes the keyboard. Typing goes on in the shell and a key that is held down presses nothing.
A button that allows something works only after what it stands for has been on screen for 0.7
seconds in the window somebody works in, counted from when it was drawn: coming back to Mullion starts
that time again. A click also counts for nothing until the button has stood in its place that long. A
request that comes and goes doesn't move the buttons, so it can't keep a yes from working. Refusing
and blocking work at once. The buttons look as usual all the time. A press that didn't count changes the line
under them: "That was too quick, press again to allow", or, behind another window, "Bring Mullion to the front,
then press again to allow". A request that joins a question rests alone: it is
drawn faint, and until then a yes covers only the others, with the number on the button. `Ctrl+Shift+Y`
(`openOutsideControl`) puts the keyboard on the question, not on a button; Tab and the arrows go on
from there, Esc goes back. A screen reader hears a question arrive.

With Mullion behind another window its taskbar button flashes until it comes forward. In Settings it
can be a notification instead that says who asks and why, or nothing. The notification has no buttons:
pressing it brings Mullion forward and answers nothing, unless that alone brings the tab to the front that was asked for. A window without a taskbar button always
sends one, unless it is to do nothing.

When the time is over, or the program stops waiting, and no other question is open, the card stays where it is and
says "Refused", why, and that nothing was done. In the place of the answers it has "Allow next time". It closes
after 8 seconds with Mullion in front, or once a key is pressed or something else is clicked; the key goes to the
shell as usual. A new question takes its place at once.

Streamer mode puts dots over what looks like a secret here too, in the text, the reason and the list.
A line says so, and shows it with a press. Until then nothing can be allowed, since the dots may cover
the command itself; refusing works. What was shown stays so for these requests, and one that joins them
with something to hide is hidden again.

An action that closes or restarts tabs or panes is only allowed once at a time. "Everything for an
hour", "Allow everything for a while" and "Allow" for running actions cover those too, and their labels say so where
they are chosen. An action that can also put the window in front of others says that as well, and so
does one that is asked about a second time because what it would end has changed.

The badge appears with the first request and opens a list of the latest ones. Requests of one
program that want the same of the same tab and ended the same way are one row with a count, unless that is turned
off in the list. A row opens when it is pressed and shows the reason, how it ended and who started it.

With asking on for the first time, a card says which programs did more than read over the pipe in the last 30 days,
going by the activity log. Programs Windows can tell apart have a tick box, so that the ones in daily use can be
allowed together: "Keep 2 allowed" allows each what it did before, with the actions it lists, and nothing else. One
with a publisher that was there in the last 7 days is ticked already. "Ask for all" allows none, and × puts the choice
off. Scripts have no tick box, because "always" takes a [key](#keys); if there are only scripts,
the card has nothing to choose and closes with "Got it". Two names of scripts from
the same place, of which one is the start of the other, are one row there, and a script that did something
only once has none. Only the rows are joined: each name is still asked about by itself.

If an answer can't be saved, Settings says so and why. It holds until Mullion closes, and Mullion
keeps trying to save it.

### Who is asking

Mullion goes by what Windows says about the process on the pipe, looked up when it connects, never
by what the program says about itself:

| The process | Name in the question | "Always" is tied to |
|---|---|---|
| One that Windows can't say enough about: its file isn't the one it runs, or it runs as administrator or as another user | The start of `caller`, in quotes, with a warning | Nothing. It is asked about each time. |
| Its own program, signed | Product name from its file | The file's path and publisher |
| Its own program, not signed | File name | The file's path and content; a changed file, or a copy elsewhere, asks again. Blocked, it is blocked wherever it lies. |
| Something that runs other people's scripts (PowerShell, `cmd`, Python, Node, Windows Script Host, AutoHotkey, VS Code, a shell or other interpreter, an editor or a debugger that takes commands), the exe of a .NET program, or anything from WSL | The start of `caller`, in quotes | A key |

A file's path isn't enough, since a process keeps the path it was started with after its folder was
renamed and another file put there. So Mullion compares the file with what the process really runs.
Windows has no documented call for that; it uses `NtQueryInformationProcess` with
`ProcessImageFileMapping`, and a program is unknown if that fails for whatever reason. A program that
runs scripts is recognized by its file's own name, its version information and what it is built
from, so a renamed copy or a hard link is still one.

The exe of most .NET programs only starts the library beside it, and stays the same file with the same
signature when that library is another one. So an exe counts as one that runs scripts if it looks for
.NET (`hostfxr`), or if a `.dll` or `.runtimeconfig.json` of the same name lies beside it at that moment.
That can take in a program that only happens to have such a library. It works like a script then: it
needs a key to be allowed for good.

A blocked program of the last kind is blocked by the name it gives. The command line, the parent
process and the script's file are shown under "can be made up" and decide nothing.

### Keys

A script says it can keep a key with `"canKeepKey":true`. If the person then chooses "always" (or an
hour), the answer to that request carries the key, once:

```json
{"op":"send-input","pane":"1.0.3","text":"npm test","canKeepKey":true}
{"ok":true,"key":"mk_…@WindowsTerminalDev_8wekyb3d8bbwe"}
{"op":"send-input","pane":"1.0.3","text":"npm test","key":"mk_…@WindowsTerminalDev_8wekyb3d8bbwe"}
```

The key is 160 random bits. Mullion keeps a hash of it and shows it nowhere again: it is taken out of
the activity log, the list and every text a program sends. A wrong key, or one taken back, counts as
none. Without `canKeepKey` the person can only allow an hour, and that then covers everything that
runs in the same host in that one tab.

Behind the `@` is the Mullion it is for: its package, or the path of its exe if it has none. Any
program can open a pipe called `wt-control-<pid>`, and one that is sent a key has it. So before you
send one, ask Windows which process is on the other end (`GetNamedPipeServerProcessId`), and compare
its pid with the one in the pipe's name and its package or path with the key. A text you type is worth
the same check: whoever is on the other end reads it. The part behind the `@`
is not a secret, and Mullion takes the key with or without it.

`mullion-pipe` and `mullion-pipe.ps1` do that. They send `MULLION_KEY` only to the Mullion it is
for, print a key they receive on stderr, and say `canKeepKey` when `MULLION_KEEP_KEY=1` or a key is
set. `send` and `focus` send nothing at all to a program that isn't a Mullion. They store none: every agent runs the same file.

### The reason

It is shown to the person as a small part of Markdown: bold, italics, code, code blocks, lists and
links. A link shows its real address beside its name and can't be pressed. There is no HTML, and
pictures are dropped; nothing is ever fetched. Control characters, invisible ones and those that
change the direction of text are taken out, of the reason and of the name.

### Where the answers are kept

`outside-control.json` beside `settings.json`, written whole or not at all. "For an hour" and "only
in this tab" live in memory and end with Mullion. A file that can't be read is set aside as
`outside-control.broken-<date>.json`, and Mullion asks about everything, reading included. It never
counts as a yes.

If the file can't be written, the settings page says so and Mullion tries again every 5 seconds.
Until then your change holds in memory: a key you took back stays taken back, and a program you
blocked stays blocked, until Mullion closes.

### What this does not protect against

It stops a program from using the pipe without you knowing. It is no wall between programs that
run as you: Windows doesn't separate those, and one of them can

- press keys and click with `SendInput` like you, without the pipe;
- change `settings.json` or `outside-control.json`, and so allow itself anything;
- write lines into the activity log, and so be offered as a program you have used before when asking
  is turned on. The list says what each would be allowed;
- read a key another program keeps in a file or its environment, and use it;
- load itself into an allowed program, change a library that lies beside it, or start one that does what
  it is told: an allowed editor or launcher acts for whoever controls it. Mullion knows the common ones
  that run scripts. One it doesn't know, or one that hides what it is, counts as a program of its own;
- start Mullion with a command line, such as `mullion -w 0 new-tab`. That opens a tab or a pane, or brings
  one to the front, in the window that is there, as Windows Terminal does. It can't type into a shell that
  is already running;
- start from a file and change what is in the file afterwards, which takes calls that no ordinary
  program makes. Windows still says it runs that file. For a program in a folder that only an
  administrator can write to, nobody can do that;
- put another file by the same publisher at an allowed path, an older version for instance;
- change its own file after it was blocked, or run in a way that makes it unknown. It is asked about
  again then, not refused. While asking is off for a kind, or everything is allowed for an hour, that
  covers unknown programs as well;
- make a pipe and hand it on: Windows names the process that made it, even after that one has ended.
  To get a key that way, a Mullion that starts later has to be given the same process id by chance;
- start a Mullion of its own. `mullion-pipe` tells it from yours by its package or its path, so a
  key for a Mullion that lies in a folder other programs can write to is only as safe as that folder;
- answer on a pipe with Mullion's name. `mullion-pipe` talks to Mullion only. A client of your own has to
  look for itself who made the pipe before it believes what is said there;
- turn streamer mode off once it may run any action, so that secrets show on a screen you share;
- say that you or somebody else started it, or use the 10 seconds after you followed a `stith` link to bring
  a tab to the front, before the program you meant does;
- give any name. A name in quotes is a claim. A script that is blocked by name and comes back under
  another one is asked about again, not refused;
- ask again right after a no, or fill the 20 places, so that others get `busy`.

A program that runs as administrator or as another user is outside of this altogether. And a yes is
a yes to what was shown: what a shell does with the text, or an action with its arguments, isn't
looked into.

## Security

The pipe can type into the user's shells, so:

- Unless Mullion [asks first](#asking-first), the DACL is the whole story: current user SID only, no
  `PIPE_ACCESS_*` defaults, not Everyone, not Authenticated Users, no remote clients.
- The op set is exactly the ones above. `list-panes`, `capture-pane`, `send-input` and `focus-pane`
  have no file access, no settings mutation, no way to spawn a pane or a process and no way to close
  one. `install-skill` writes the skill's own files and nothing else.
- `hover-cell` can only show what the mouse would. It follows no link and presses nothing in a card. A
  hover does fetch the link's preview, under the same rules and the same consent as any other.
- `run-action` is the exception, and knowingly so: it can do nearly anything a key binding can,
  which includes opening tabs and panes (and so starting processes) and closing them. It is a
  deny-list, not an allow-list, because the point is that the vocabulary is the settings file's;
  what it refuses is [listed above](#refused-actions): nothing that opens or raises a window, runs
  a modal loop, elevates, crashes the process, or writes `settings.json`. **The pipe still cannot
  change settings**: `saveSnippet`, the one action that writes the settings file, is refused, and
  opening the file in an editor is refused with it. `exportBuffer` with a `path` does write that
  file, as it would from a key. Every `run-action` must carry `requireContains`, so a stale address
  fails as `needle-gone` instead of acting on someone else's pane. It widens nothing an attacker on the pipe did not already have: `send-input`
  can type any command into a live shell, which is strictly more than any action can do. What it
  adds is the app's own commands, recorded like every other request.
- `focus-pane` widens nothing an attacker could use. Focus is not input: it types nothing, and a
  caller who can reach the pipe can already write into any pane directly with `send-input`, which is
  strictly more powerful. What it can do is pull a window to the front, which is the same thing a
  notification toast's click already does, and it is behind the same current-user DACL.
- Connections are traced at measure level; **the text being written never goes into a trace**,
  because session titles and command lines would end up in telemetry. It *is* recorded in the
  activity log - see [Recording](#recording) - which is a file in this user's own package folder,
  not a trace, and exists precisely so you can see what was typed into your shells and by whom.
- `controlPipe: false` removes the endpoint entirely.

## Recording

Every request is recorded, including the ones that fail and lines that never parse - a client
writing garbage into the pipe is exactly the one worth knowing about. Two places show it:

**The activity log** (`activity.jsonl` beside `settings.json`; Settings → Activity) gets one
`controlPipe` event per request:

| Field | For a pipe request |
|---|---|
| `exe`, `pid` | The **client**: the process on the other end of the pipe (`GetNamedPipeClientProcessId`), asked once per connection. |
| `parentExe`, `parentPid` | Its parent. Clients are often a short-lived `powershell.exe`; the parent is what started it. |
| `commandLine` | What was asked, on one line: `send-input 1.0.3 "echo hi\r"`. Control characters are spelled out, so whether the Enter was sent is visible. A `run-action` shows its action as the JSON it was sent as, then its guard: `run-action 1.0.3 {"action":"scrollUp","rowsToScroll":10} requireContains "$ "`, or `run-action 1.0.3 "clearBuffer" requireContains "$ "`. |
| `ancestry` | The parent and every ancestor Windows still knows, nearest first: `wslhost.exe 20440 < wsl.exe 1234`. The walk stops at a pid whose process is younger than its child (a reused pid) rather than name a stranger. |
| `reason`, `caller` | What the client said: why it asked, and who it is. Empty on a request refused for lacking them. |
| `outcome` | How it ended: `ok`, or the error code it was answered, plus what came back (`3 panes`, `812 chars`, the pane focus-pane landed on, and for run-action the pane it ran in and `handled` or `not handled`: `ok, 1.0.3 handled`; for hover-cell the kind: `ok, line`). Records written before version 2 kept this in `reason`; the Activity page reads them that way. |
| `op`, `target`, `result` | The same, unpacked, for a script that would rather not parse `commandLine`. |
| `answer`, `answeredBy` | Only when Mullion asks. `allowed`, `refused`, `blocked` or `noAnswer`; and by `person`, `saved`, `setting`, `allowAll`, `nextTime`, `textBefore` (the Enter after an allowed text), `link`, `inFront` (the tab was there already), `timeout`, `away`, `hungUp`, `limit` (too many waiting), `tooLong` or `noReason`. The Activity page counts `noAnswer` as refused, since nothing was done. |
| `title`, `detail` | Only when Mullion asks. The tab's title then, and the action's name in words. |
| `looksLike` | Only when Mullion asks. What the program looks like: `pwsh.exe running deploy.ps1, started by Code.exe`. Can be made up. |
| `origin` | An object with what the request said about [who started it](#who-started-it), cleaned. Left out if it said nothing. |
| `answerAfterMs`, `answerSince` | How long the program waited, and since when or until when a saved answer holds, in milliseconds since 1970. Left out where there is none. |

send-input text and a run-action's JSON are kept in full up to 4096 characters, then cut with a count of what was dropped;
filters and needles up to 256; an unparsed line's first 512 bytes. The log is governed by the
`activityLog` and `activityLogMaxKilobytes` settings like every other event - turning the activity
log off stops recording pipe requests too.

What a `run-action` does to tabs and panes is recorded as well: a pane, tab or window it closes, and
a pane it opens, gets its own `paneClose`/`tabClose`/`windowClose`/`paneOpen` row with
`cause: "controlPipe"`, the action's settings name in `action`, and this request's `caller`,
`reason` and `origin` copied onto it, so "who closed my tab" is answered on the close row itself.

**The tab row**, while Mullion asks, has the badge under [What the person sees](#what-the-person-sees):
with the latest requests and whether each was allowed or refused, and why. Settings → Activity says the same in
the same words, with *Allowed* and *Refused* to choose from.

With asking off it grows a small badge the first time a window sees a pipe request, and keeps it for
the rest of that window's life. The number beside it counts requests since its list was last
opened; the list holds the latest ten rows, newest first: the op, the pane and the result, the
client's reason, and its caller and process (the process chain is the row's tooltip). Repeats -
the same op, target and request from the same program, caller and reason, answered the same way -
are grouped into one row with a count and the time of the first, so a client polling every few
seconds is one line; the *Group identical* box above the list turns that off for the window. Its
last row - *Show all in Activity* - opens Settings → Activity filtered to
*Outside control*. Every window gets every request: the badge says the pipe is in use at all, not which
window was touched. A window opened later starts with no badge until the next request.

The pipe thread does none of the UI work: it records into the activity log (which formats on the
caller and appends on a threadpool timer) and **posts** `WM_CONTROL_PIPE_ACTIVITY` to the emperor,
so the client already has its answer before any of this happens.

## How it fits together

| Piece | Where |
|---|---|
| Wire format: parsing, formatting, pane ids | `src/cascadia/WindowsTerminal/ControlPipeProtocol.h` |
| The pipe itself: threads, DACL, framing, I/O | `src/cascadia/WindowsTerminal/ControlPipeServer.cpp` |
| Marshalling onto the UI thread (`WM_CONTROL_PIPE_REQUEST`), window enumeration | `src/cascadia/WindowsTerminal/WindowEmperor.cpp` |
| Pane enumeration, capture, input, focus and actions, per window | `src/cascadia/TerminalApp/TerminalPage.ControlPipe.cpp` |
| The hover itself (`hover-cell`) | `src/cascadia/TerminalControl/TermControl.HoverCell.cpp` |
| Reading an action (`run-action`) | `ActionAndArgs::Deserialize`, the settings model's own parser |
| Viewport read and match | `ControlCore::ReadViewportText`, `ControlCore::ViewportContains` |
| Tests for the wire format | `src/cascadia/UnitTests_Control/ControlPipeProtocolTests.cpp` |
| Which actions and arguments a program may ask for | `src/cascadia/inc/OutsideControlActionTable.h` |
| An action the way a question shows it | `OutsideControlActions.h` beside it |
| Asking first: the rules | `src/cascadia/inc/OutsideControlGate.h`, without WinRT or Windows calls |
| Who started it, tab titles | `OutsideControlOrigin.h` beside it |
| Allowed or refused, and why, from the log or the list | `OutsideControlRecord.h` beside it, with the words in `OutsideControlParts.h` |
| Who is asking, keys, the file, the reason | `OutsideControlIdentity.h`, `OutsideControlKeys.h`, `OutsideControlStore.h`, `OutsideControlText.h` beside it |
| All of them together, safe from any thread | `OutsideControlService.h` beside it |
| The same for the windows and the settings pages | `OutsideControl` in `TerminalSettingsModel/OutsideControl.idl` |
| Between the pipe and that | `src/cascadia/WindowsTerminal/ControlPipeAsking.h` |
| Looking a request up without doing it | `TerminalPage::ControlPipeInspect`; `ControlPipeWouldEnd` finds the panes an action would close, and the pipe's thread looks at what runs in them |
| Tests for all of it | `src/cascadia/UnitTests_Control/OutsideControl*Tests.cpp` |
| Describing a request for the record (`DescribeRequest`, `SummarizeCall`) | `src/cascadia/WindowsTerminal/ControlPipeProtocol.h` |
| Identifying the client, reporting each request | `ControlPipeServer::_identifyClient`, `_report` |
| Writing the `controlPipe` event, broadcasting to windows | `WindowEmperor::_setupControlPipe`'s observer, `_broadcastControlPipeCall` |
| The question, its answers, the first start and the list | `src/cascadia/TerminalApp/OutsidePanel.{h,cpp}` |
| Where it hangs, the tab marks, the notification, the shortcut | `src/cascadia/TerminalApp/TerminalPage.OutsideControl.cpp` |
| Which window asks, and the clock | `WindowEmperor.cpp` |
| Colours, icons, the reason and other parts both sides draw with | `src/cascadia/inc/OutsideControlParts.h` |
| Settings → Outside control, and its programs | `TerminalSettingsEditor/OutsideControlPage.*`, `OutsidePrograms.*` |
| The requests on the Activity page | `TerminalSettingsEditor/OutsideActivity.*` |
| The badge and its list with asking off | `src/cascadia/TerminalApp/TabRowControl.{xaml,cpp}` |
| The Activity page's filter and "show all" landing | `TerminalSettingsEditor/Activity.cpp` (`ShowOnlyKind`), `MainPage::NavigateToActivity` |

`WindowEmperor` hosts the server because it owns every `AppHost` in the process, which is what pane
enumeration across windows needs. The pipe threads never touch a pane directly; they `SendMessage`
to the emperor's message window, which runs the whole operation on the UI thread and hands back a
plain struct.

## Trying it

With the Terminal window **minimised**, from PowerShell:

```powershell
$name = [System.IO.Directory]::GetFiles('\\.\pipe\') |
        Where-Object { $_ -like '*wt-control-*' } | Select-Object -First 1
$name = Split-Path $name -Leaf
$c = New-Object System.IO.Pipes.NamedPipeClientStream '.', $name, 'InOut'
$c.Connect(2000)
$w = New-Object System.IO.StreamWriter $c; $w.AutoFlush = $true
$r = New-Object System.IO.StreamReader $c
$who = '"reason":"trying the pipe by hand","caller":"interactive PowerShell (pid ' + $PID + ')"'
$w.WriteLine('{"op":"ping",' + $who + '}');       $r.ReadLine()
$w.WriteLine('{"op":"list-panes",' + $who + '}'); $r.ReadLine()
$w.WriteLine('{"op":"capture-pane","pane":"1.0.0","lines":20,' + $who + '}'); $r.ReadLine()
$w.WriteLine('{"op":"send-input","pane":"1.0.0","text":"echo hello-from-the-pipe",' + $who + '}'); $r.ReadLine()
$w.WriteLine('{"op":"send-input","pane":"1.0.0","text":"`r",' + $who + '}'); $r.ReadLine()
$w.WriteLine('{"op":"run-action","pane":"1.0.0","action":"clearBuffer","requireContains":"hello-from-the-pipe",' + $who + '}'); $r.ReadLine()
```

The command runs in that pane, the buffer is then cleared, and the window stays minimised and
unfocused throughout.

## Relationship to upstream

| | This pipe | upstream [PR #20461](https://github.com/microsoft/terminal/issues/20461) (`wtcli`) |
|---|---|---|
| Transport | named pipe, DACL'd to the user | classic COM, per-brand CLSID, `OpenConsoleProxy.dll` |
| Reachable from WSL / any language | yes, it's a pipe | needs a COM client |
| Pane addressing | `window.tab.pane` | connection `SessionId` GUID |
| Read | viewport-bounded | `ReadEntireBuffer()`, then split |
| Write into a pane | yes, with an atomic guard | **no, by design** |
| Mutating ops (new-tab, split, kill, focus) | focus, and any bindable action through `run-action` | yes |

The overlap is real but the shapes don't compose: upstream's surface omits the one operation this
exists for, and its transport can't be reached from where the client lives. If `wtcli` lands, the
`session` field above is the bridge — it is the same id upstream addresses panes by.
