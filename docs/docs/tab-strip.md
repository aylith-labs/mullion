# Tabs and the tab strip

Where the tabs sit, how wide they are, and what each one shows. These live under
**Appearance → Tab strip**.

## Tab position

Four choices, and the interesting ones are the sides.

| Position | What you get |
|---|---|
| Top | The usual strip along the top. |
| Bottom | The same strip, along the bottom. |
| Left | A **vertical sidebar** down the left, which you resize by dragging its inner edge. |
| Right | The same sidebar, on the right. |

The vertical sidebar is the reason to care. A tab in a horizontal strip gets a few
characters of title before it is cut off; a tab in a sidebar gets a whole line, so long
titles — branch names, working directories, agent sessions — stay readable. With many tabs
open the sidebar also scrolls sensibly, whereas a horizontal strip compresses.

A tab in which a coding agent runs shows the icon of that agent. See [Agents](agents.md).

> [!NOTE]
> Only **Top** can draw the tabs into the title bar. Choose Bottom, Left or Right and the
> window gets a normal title bar above the content, because there is no longer a tab strip
> up there to put in it.

There is an action for this — `toggleVerticalTabs`, bindable on the
[Shortcuts](keyboard-shortcuts.md) page — which flips between Top and Left. It deliberately
does not cycle all four: a binding whose effect depends on where you already are is
unpredictable to press. Bottom and Right are reachable here and in `settings.json`.

The action changes the position for the current session only; the next settings reload puts
it back. Set it here to make it stick.

## Tab width mode

- **Equal** — every tab the same width, shrinking as you open more.
- **Compact** — inactive tabs shrink to the size of the icon, so the active tab keeps its
  title.
- **Title length** — each tab is as wide as its own title needs.

Compact pairs well with Top; Title length pairs well with a sidebar.

## Profile icon on tabs

Whether the profile's icon appears on its tab: **Show in colour**, **Show in one colour**, or
**Hide**. Monochrome is the quiet option — you keep the at-a-glance distinction between
PowerShell and a WSL distribution without a row of coloured logos.

This setting **overrides the active theme**. A theme can set an icon style of its own; set
this and yours wins, leave it alone and the theme decides.

## Close button on tabs

**Always**, **On hover**, **Active tab only**, or **Never**.

Middle-clicking a tab closes it whichever one you choose, so *Never* removes the button you
keep hitting by accident without removing your ability to close a tab. This also overrides
the active theme.

## Pinned tabs

Right-click a tab and pick **Pin tab** to keep it at the front of the row. A pinned tab

- is as small as its icon, so many of them fit. Turn off
  `pinnedTabsShowIconOnly` to keep the titles. In a strip on the left or right they always do.
- has no close button, and stays when you close other tabs, close the tabs after it, or
  middle-click it. *Close tab* in its menu and the close shortcut still work.
- stays pinned when the window is restored, and when you move it to another window.

You can drag a pinned tab among the other pinned ones, and the rest among themselves. The
action is `toggleTabPinned`, so you can give it a shortcut.

## Tab groups

Put tabs that belong together in a group with a name and a color. Right-click a tab and open
**Tab group**: *New group...* asks for a name, and the groups you already have are listed below.

The first tab of a group carries its name, the others a bar in its color.

- **Click the name** to collapse the group to just that, and again to expand it. The tab you are
  in stays visible. When a hidden tab rings the bell or its program is waiting for you, the name
  shows a question mark.
- **Name and color...** in the menu opens a panel where you can also move, ungroup or close the
  whole group, or open a new tab in it.
- **Drag a tab** between two tabs of a group to add it, or away from the group to take it out.

A new tab can join a group by itself, with `newTabGroup`:

| Value | A new tab joins |
|---|---|
| `none` | No group. This is the default. |
| `currentTab` | The group of the tab you were in. |
| `folder` | A group for its folder. It is made when a second tab starts in that folder, and named after it. Your home folder doesn't count. |

Groups come back when the window is restored. A pinned tab is never in a group.

For [shortcuts](keyboard-shortcuts.md) there are `groupTab`, `ungroupTab`, `toggleTabGroup`,
`focusTabGroup`, `moveTabGroup` and `closeTabGroup`. This one jumps to a group by name:

```jsonc
{ "keys": "ctrl+k s", "command": { "action": "focusTabGroup", "name": "Servers" } }
```

## Be told when text appears

Select text in a pane, right-click it and pick **Tell me when this appears again**. The tab shows
an eye, and when the text is printed again while you are elsewhere, it counts how often. You also
get a notification; click it to go to the text. *Stop watching for text* in the same menu ends it.

To watch for the same things every time, list them under **Watch for text** on a profile's
Advanced page, or in `settings.json`. Each entry is a
[regular expression](regular-expressions.md), and upper and lower case are the same:

```jsonc
"watchFor": ["build (succeeded|failed)", "error TS\\d+"]
```

`watchForAction` says how you are told: `tab`, `taskbar`, `notification`, or several of them.
The actions are `watchText`, with the `text` or for the selection, and `stopWatchingText`.

Text that a program paints again in the same place counts once.

## Live picture on hover

Rest the pointer on a tab and a picture of its panes appears, still running: a build scrolls,
a progress bar moves. Click the picture to switch to the tab. The selected tab shows none,
because you are looking at it.

It works with the strip on any side. You can turn it off, and set how long it waits
(`tabPictureDelay`, 400 ms) and how wide it is (`tabPictureWidth`, 500 pixels).

## Session card on hover

A tab that runs an agent session also shows a card about it when you hover the tab. It is part
of the Stith integration: see [The session card on tabs](integrations.md#the-session-card-on-tabs).

## A note on themes

Both of the last two are window settings that sit *in front of* the theme. The reason is
practical: the Terminal does not write the built-in `dark`, `light` and `system` themes back
out to your settings file, so a value stored on one of those — which is to say, on the theme
nearly everyone is using — would apply for the session and silently vanish on the next
reload. An override persists.

One consequence worth knowing: the dropdown shows *your override's* value, not the resolved
one. The defaults match what the built-in themes give, so for anyone on a built-in theme the
control reads correctly. A custom theme that sets these will show its own value in the
terminal but the default here, until you touch the control — at which point your override
takes over and the two agree again.

## See also

- [Window behaviour](window-behaviour.md) — animations, and where the settings page opens.
- [Provenance marks](fork-marks.md) — which of these settings upstream has, and which it
  only lets you set in JSON.
