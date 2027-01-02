# Window behaviour

How the application itself behaves rather than how the terminal inside it looks: whether things
animate, a pane in a small window on top, and where this settings page appears.

## Motion

**Appearance → Motion** decides whether tabs, panes, dialogs and settings pages animate.

| Choice | Behaviour |
|---|---|
| Follow Windows | Reads the system setting — Settings → Accessibility → Visual effects → Animation effects. |
| Always animate | Animations on, regardless of the system setting. |
| Never animate | Animations off, regardless of the system setting. |

*Follow Windows* is the default and is almost always the right answer: turning animations off
system-wide is a recognised accessibility need, and an app that ignores it is the problem.
Both it and *Never animate* are also in the **More options** menu (⋮) beside the filter button.
The explicit options exist for the two cases the system setting cannot express — you want a
calm Terminal and animated everything else, or the reverse.

What this actually affects: tab open and close, pane splits, dialog entry, the settings
navigation, and the expand animation on a settings group. It does not affect anything the
program running inside a pane draws.

> [!TIP]
> If settings groups feel sluggish to open, this is the setting. *Never animate* makes an
> expander snap open instead of easing.

## A pane in a small window

*Pop out the pane* in a terminal's right-click menu moves that pane to a small window without a
frame, on top of everything else. Use it to keep an eye on a build or a log while you work in
another program.

- The program keeps running, and you can type in the small window as usual.
- Its place in the tab is kept. Close the small window, or press *Put it back*, and the pane is
  where it was.
- Move the pointer to the top edge of the small window for a bar to drag it by. Drag its edges to
  resize it. The next one opens where you left it, and a second one goes above the first.
- Close the tab or the pane it came from, and the small window closes too.
- When Mullion restores your tabs, the pane is back in its tab.

The action is `popOutPane`. It does both, so one key pops a pane out and puts it back:

```json
{ "keys": "ctrl+shift+u", "id": "Terminal.PopOutPane" }
```

## Dim the panes you aren't in

With several panes in a tab, **Appearance → Dim inactive panes** makes the one you type in stand
out. The number is how strong the dimming is, in percent; 0 turns it off, and that is the default.

Text and images fade into the background of their own pane. Choose a colour, such as black, to dim
every pane with that instead. A pane that gets what you type in another one, because input goes to
all panes, isn't dimmed. Nor is any pane while Windows uses a contrast theme.

In `settings.json` these are `inactivePaneDim` and `inactivePaneDimColor`.

## See that a new pane is starting

A pane is empty until its shell has started, which can take seconds. With **Appearance → Show that a
new pane is starting**, a light in Windows' accent colour runs around the pane until the prompt is
ready. It's off by default. In `settings.json` it is `showPaneStarting`.

[Shell integration](shell-integration.md) tells Mullion when the prompt is there. Without it, the
light goes once the shell's first output has come to a rest, and after eight seconds at the latest.
You won't see it with a shell that starts in an instant, or in a very small pane. If animations are
off, the edge is lit without moving.

## Where settings open

**Interaction → Open settings in** decides what happens when you open the settings.

| Choice | What you get |
|---|---|
| A tab | Settings as a tab in the current window. Upstream's only behaviour. |
| A dialog over the window | Settings floating over your terminal, which stays visible behind it. Closes with `Esc`. |
| Its own window | A window of their own, in a process of their own. The default: if the settings crash, [your terminals go on](session-restore.md#after-a-crash). |

Each suits a different habit:

- **A tab** is right if you treat settings as a place you go and come back from. It costs
  you a tab slot while it is open.
- **A dialog** is right for a quick change you want to *see* take effect — your terminal is
  still on screen behind it, so you can watch a colour scheme or a font size land. `Esc`
  dismisses it, so it costs nothing to open.
- **Its own window** is right for a long session of editing: you can put it on a second
  monitor, alt-tab to it, and resize it independently of the terminal. It comes back where you
  left it.

The choice applies from the next time you open settings; it does not move a settings page
that is already open.

## See also

- [Tabs and the tab strip](tab-strip.md) — where the tabs sit and what they show.
- [Provenance marks](fork-marks.md) — both settings on this page are additions.
