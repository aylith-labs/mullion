# Links that open Mullion

A `mullion://` link on a web page, in a note or in a chat opens a folder, a workspace or a running
tab in Mullion. Put one in a project's README, in a runbook or in a dashboard.

They are off until you turn on **Interaction → Open mullion:// links**. Until then, Mullion opens for
a link but only says that they are off. The portable build doesn't even open: it registers the links
with Windows when you turn them on, and removes them when you turn them off.

## What a link can do

| Link | What it does |
|---|---|
| `mullion://open?folder=C:/src/app` | Opens a tab in that folder |
| `mullion://open?profile=Ubuntu&folder=~/app` | The same with a profile, by its name |
| `mullion://workspace?name=work` | Opens a saved workspace, or goes to it if it is open |
| `mullion://session?id=…` | Goes to the pane with that `WT_SESSION` |
| `mullion://run?command=git%20status&folder=C:/src/app` | Runs a command in a new tab, after asking you. The tab stays open when the command is done |

Write a space as `%20`, `&` as `%26` and `%` as `%25`. A tab opens in the window you used last.

## What a link can't do

Anyone can write a link, so there is little that one can do without you:

- **A command never runs before you agree to it.** Mullion shows the exact command, and *Cancel* is
  the answer that `Enter` gives. Text that would display as something else, such as line breaks or
  characters that reverse the text, makes Mullion refuse the link.
- A link can't open a folder on another computer. That would send your Windows sign-in there.
- No link can change a setting, type into a pane or read one.
- A link with anything in it that Mullion doesn't know does nothing at all.

## For programs

With links turned on, `mullion.exe "mullion://open?folder=C:/src/app"` does the same. A program that
wants more, such as reading a pane, can use the
[control pipe](https://github.com/aylith-labs/mullion/blob/main/doc/control-pipe.md).
