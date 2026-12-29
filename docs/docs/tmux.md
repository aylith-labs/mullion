# tmux

The windows of a tmux session can be tabs of Mullion, and its panes can be panes. You scroll, search,
select and drag borders as anywhere else, and the session goes on when the window closes, or the
connection to the machine it runs on.

Turn it on at **Profiles → your profile → Terminal Emulation → Show tmux windows as tabs**, or with
`"tmuxControl": true` in that profile. Then start tmux in control mode:

```sh
tmux -CC                          # a new session
tmux -CC attach                   # the one you had
ssh server -t tmux -CC new -A -s work
```

A program in the terminal can open tabs this way, which is why it is off until you turn it on.

## What does what

| In Mullion | In tmux |
|---|---|
| New tab, with the button or the shortcut, next to a tab of tmux | A new window |
| Duplicate tab | A new window in the same folder |
| Split a pane, zoom it, swap it with another, drag a border | The same |
| Go to another tab or pane | The same, so another client of the session sees it |
| Rename a tab | Renames the window. Without a name, tmux names it |
| Close a tab or a pane | Ends it, with the program in it |
| Close the whole window | Detaches. Everything goes on |

What somebody does to the session elsewhere, or a script with `tmux split-window`, shows up here too.

The menu of the new tab button still opens your other profiles, as tabs that aren't of tmux.

## Leaving

The tab you started tmux in stays there. Press `Q` in it to detach: the tabs of tmux close, and the
session goes on. `tmux -CC attach` brings them back, with what was printed in the meantime.

With **Settings → Session Restore**, the tab attaches to its session again after a restart.

## Limits

- All panes have the size that tmux gives them, in whole characters. There can be a small space
  between the last line and the border.
- The tabs and panes of tmux stay in the window they are in. They can't be dragged to another one.
- The prefix key of tmux, its status line and its copy mode don't exist here. The shortcuts of
  Mullion do that.
