# Link tooltips

Hover a URL in the terminal and a card appears beside it, one line high. At its simplest it tells you
where the link really goes — which is the whole point, because the text of a link and its
destination are not obliged to agree. Beyond that it carries buttons for doing something
with the link, and, when an [integration](integrations.md) recognises it, a live preview of
what is behind it.

All of this lives on the **Link Tooltip** page, which has two halves: **Defaults**, which
apply to every link, and **Rules**, which change the defaults for links that match.

## What counts as a link

Three different things, and you can enable them separately under *Which links respond to a
click*:

- **Automatically detected URLs** — anything in the output that looks like a URL.
  One that a program broke over several rows, in a box or with an indent, is still one link.
- **Links the program marked as links** — a program can mark text as a hyperlink with an
  OSC 8 escape sequence, which is how `ls --hyperlink` and many build tools produce
  clickable output.
- **Matches from your rules** — a rule of kind *Text* turns any pattern you like into a
  hoverable match, even though nothing in the output said it was a link. This is how an
  issue key such as `ACME-8209` becomes clickable.

## The card

The card starts as **one line**: the state of a ticket or pull request, its title, its number and how
long ago it changed. The arrow at its start opens the **full card** in the same place, with tabs for the
description, the comments and the details, and folds it again. Files and pictures always open as the
full card.

- **Resize** it by its corner or edges. The size is kept for each kind of card; double-click the corner
  for the default size.
- **Pin** it to keep it open. Drag its top line to move it; other links open a card of their own. Pin
  again closes it.
- **⋯** has the rest: copying, showing the file in Explorer, **Edit fields**, and the rule for this link.
- **Edit fields** chooses rows of fields under the title, for every link of that kind.
- `Ctrl+Shift+L` moves the keyboard to the open card. `Space` opens and folds it, `Esc` leaves it.

## The preview pane

**Show in pane** puts the full card into a pane beside your output. It has the same tabs, fields
and buttons, and only its text scrolls. The next link you send there takes its place. Three buttons
at the end of its title belong to the pane:

- **Follow the links you point at** shows each link the pointer rests on. No cards open in that
  tab until you turn it off or close the pane.
- **Keep this link** lets other links show only while you point at them.
- **Close pane**, in the corner, closes it.

`F5` in the pane asks again, or reads the file again. **Refresh** is also under **⋯**.

## Opening a link from the keyboard

`Ctrl+Shift+O` puts a letter on every link on screen. Type the letter to open that link, or
press `Escape` to put the letters away. Two more actions copy the link or show its card; they
have no keys until you give them some on the **Shortcuts** page. Choose the letters under
*Letters for link labels*.

## Defaults

| Setting | What it decides |
|---|---|
| Open links as | What you see first when you point at a link: **One line** or the **Full card**. |
| Details of web pages | Whether a plain web link shows the page's title, description and picture. **Ask** puts a button for it on the card. No cookies are sent. An address on your own network always asks, and one that looks like it holds a key is never read. |
| File cards | The rows of fields under the name of a picture, a video, a document or another file. |
| Make links clickable | Whether a click follows a link at all. Off, hovering still highlights and still shows the tooltip — you pick an action from the card instead. |
| Primary action | The chord that follows a link, and what following it means. A left-click chord acts on release and only if the click did not become a selection, so dragging across a URL still selects it. |
| Alternative action | A second chord for doing something else with the same link. |
| Show buttons on the link tooltip | Turns the whole button row off. Which buttons it has is chosen inside. |
| Delay before the tooltip appears / disappears | In milliseconds. The hide delay is the time you have to move the pointer onto the card to use its buttons, so `0` puts them out of reach of the mouse. |
| Maximum width | How far a URI may run before it wraps, in device-independent pixels. `0` for no maximum. |
| Show which rule matched | Names the rule in the card's **⋯** menu, beside **Edit the rule for this link**, and says so when no rule matched. |
| Show link details in a pane instead of a tooltip | Sends the details to a pane rather than a hover card. |

The built-in buttons are **Open**, **Copy link**, **Copy path**, **Show in Explorer** and
**Show in pane**. Which of them apply depends on the link: *Copy path* and *Show in
Explorer* appear for links that resolve to a file. An integration can add a **Page** tab
to the full card, which shows its service's own page for the link.

## Rules

A rule is a set of match criteria plus the settings it changes. **Rules higher in the list
win**: the first enabled rule that matches a link decides its tooltip and its click
actions. Nothing merges.

### How the list is ordered

By default the rules are grouped by **platform** — the service a rule is about — and sorted
by name inside each group. The platform is worked out from the rule's integration, name and
pattern, so a rule called "GitHub pull request" lands in the GitHub group without being told
to. The groups are drawn in a fixed order:

> GitHub · Unblocked · Jira · Slack · Stith · shefrd · git · files · custom

Because order is precedence, that order is doing real work. Unblocked sits above Jira
because a specific task ID has to be tried before Jira's broad `PROJECT-number` matcher
would swallow it. Rules the Terminal cannot place go into **custom**, which is last — so a
rule of your own never silently outranks a built-in one.

Turn on **Arrange rules by hand** and the groups collapse into one flat list you drag into
whatever order you want. Use it when you need a rule of your own to win over a grouped one.
**Expand all** and **Collapse all** work on the groups when automatic ordering is in effect.

### Matching

| Field | Effect |
|---|---|
| Match kind | **Link** matches detected and embedded hyperlinks. **Text** matches the terminal's output, turning what it finds into a hoverable match. |
| URI schemes | Comma-separated, e.g. `https, stith`. Empty matches any scheme. |
| Pattern | A [regular expression](regular-expressions.md). For a Link rule it is looked for anywhere inside the link and is case-insensitive; for a Text rule it is searched for in the output, case-sensitively, and whatever it finds becomes the match. Empty matches any text. |
| File type | Only applies to links that resolve to a file path. *None* does not constrain by type. |
| Custom file extensions | Comma-separated, e.g. `log, ini`. Merged with the file type group above. |

The file-type groups are Image, Video, Audio, Media, Source code, Document, Archive and
Executable — so "preview any image I hover" is one rule with no pattern at all.

### Overrides

Everything a rule changes is an **override**: tick the box to take the setting off the
defaults, leave it clear to inherit. Show delay, hide delay, maximum width, the button list
and pane-versus-tooltip all work this way, so a rule only states what is different.

Primary and alternative actions are per-rule too — *what* the chord does can change per
link, while the chord itself stays global. Set one to *Do nothing* to make a class of link
un-followable without turning clicking off everywhere.

### Presets

**Preset** fills a rule in from a catalogue of known services and file types: GitHub pull
requests, Jira keys, image files, source locations. Apply one, then edit what you want —
a preset is a starting point written into your rule, not a live link to anything.

**Duplicate rule** makes an independent copy of the current rule and its custom actions,
which is the quickest way to produce a near-identical rule for a second host.

### Custom buttons

A rule can add its own buttons. Each one is a label and an **action ID** — any action from
the [Shortcuts](keyboard-shortcuts.md) page. That is how a link gets a button that does
something only your setup knows how to do.

## Previews, and where they come from

If an [integration](integrations.md) recognises the link, the card shows what that
service says about it: the state, the title and the number on its first line, and the rest in the
full card. It shows a loading state while the answer is on its way and keeps the answer for a
while, so pointing at the link again is instant.

- Not configured — the card says so and never contacts anything.
- No answer — the card says why in words, such as *Jira needs a new token* or *Not found on Jira*,
  and still opens the link.

Local files get previews without any integration: Markdown has tabs for
**Formatted** and **Raw text**, source files get syntax colouring, and pictures are shown with their
size in pixels.

Paths on other computers aren't opened or previewed from printed text, and Markdown previews load no
pictures from the web.

## Everything has an off switch

Nothing here is required. Turn *Make links clickable* off and you keep the tooltips; turn
*Show buttons on the link tooltip* off and you keep a plain "this is where it goes" card;
turn a rule off and it is as though it were not written.

## See also

- [Integrations](integrations.md) — what fetches a preview.
- [Regular expressions](regular-expressions.md) — writing a rule's pattern.
- [Provenance marks](fork-marks.md) — this whole page is specific to this Terminal.
