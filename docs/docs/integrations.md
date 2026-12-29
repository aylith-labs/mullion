# Integrations

An integration teaches the Terminal what a link or a piece of output *refers to*, so that
hovering it can show you the thing itself rather than its URL. Hover a pull request and see
its title, state and reviewers; hover a Jira key printed by a build script and see the
ticket.

The Integrations page lists every integration the Terminal found, with where it came from
and a switch. A disabled integration is never contacted, whatever a rule says.

## What ships with the Terminal

| Integration | Recognises | Needs |
|---|---|---|
| **GitHub** | `github.com/<owner>/<repo>/pull/<n>`, `/issues/<n>`, `/commit/<sha>` | Nothing, if the GitHub CLI is signed in. Otherwise a personal access token. |
| **Jira** | `https://<host>/browse/<KEY>`, and opt-in bare keys like `ACME-8209` in plain text | Site host, plus your account email and an API token |
| **Slack** | `https://<workspace>.slack.com/archives/<channel>/p<ts>` permalinks, threads included | A bot token with `channels:history`, `groups:history` and `users:read` |
| **Stith** | `stith://session/<id>`, `stith://focus/<id>`, `stith://copy/<id>`, server URLs, and bare session ids | Server URL |
| **shefrd** | Multiplexer pane addresses like `w1N:p39`, and `shefrd://pane/<id>` | Stith server URL |

GitHub tries `gh auth token` first and only falls back to a stored token, so if you already
use the CLI there is nothing to configure.

## Setting one up

Open an integration and you get up to six sections.

**Settings** — plain, non-secret values: a site host, a server URL. These are saved in
`settings.json` under `"integrations"`, keyed by integration id.

**Credentials** — one box per secret, with a *stored* indicator and a **Clear** button once
saved.

> [!IMPORTANT]
> Credentials are **never** written to `settings.json`. They go into Windows Credential
> Manager (Control Panel → Credential Manager → Web Credentials) under the resource
> `WindowsTerminal/Integrations/<id>`, one entry per field. The vault is per Windows user,
> so every Terminal built from the same source sees the same stored credentials.
>
> A credential is only ever sent to the host the integration is configured for. A
> look-alike link pointing somewhere else is refused before anything is sent.

Until every required setting and credential is filled in, the integration shows **Not
configured** and is never contacted at all.

**Fields under the title** — rows of fields under the title of a card, such as priority and type.
Each kind of link has its own rows, and **Edit fields** in a card's **⋯** menu opens the same editor.

**Fields in Details** — a checkbox per field, choosing which ones the card's Details tab lists.
What you leave alone keeps the integration's own default. When an integration
groups its fields ("Details", "Development"), each group gets a tri-state header checkbox
that selects or clears the whole group at once.

**Tabs** — longer content the integration can fetch, shown behind a small tab strip
rather than among the fields: a description, a list of comments. Each has a switch.

**Detect in output** — patterns this integration can recognise in plain terminal output,
each with an **Add as rule** button. Pressing it creates a matching rule on the
[Link Tooltip](link-tooltips.md) page, which you can then rename, reorder or delete. This is
the opt-in step that makes a bare `ACME-8209` in your build log hoverable.

**Source** — read-only: either `built-in`, or the path of the file it was loaded from.

## What a card can do

Beyond showing fields, an integration can declare **actions** — something the card does to
the thing behind the link. Jira's status transitions are the worked example: press the
status on the card, choose another one, and the badge changes. **Undo** puts it back, when the
workflow allows it.

Any card can also go into a pane, with **Show in pane**: the same card, with room for a long
description or a comment thread. [The preview pane](link-tooltips.md#the-preview-pane) says how
it follows the pointer and keeps a link.

An integration whose service has a page of its own for the thing can offer it on a **Page**
tab, as Stith does. In the full card, pressing it grows the card and shows that page inside
it, with all of its tabs and sections; the card stays open while you read, and **Esc**, a
click on the terminal, or another tab of the card puts it away. In the pane, the page takes
the place of the text, and every link you show there opens straight onto its page until you
choose another tab. Links that lead off
the page open in your browser. It needs the WebView2 runtime, which Windows 11 already
includes.

## The session card on tabs

With the Stith integration on, rest the pointer on a tab that runs an agent session to see
the same card its `stith://session/<id>` link shows, with the program's own status above it.
Move onto the card to use its buttons. **Show Stith page** opens the session's page in the
card, which then stays until you press **Close** or **Esc**.

A tab with several agents side by side gets one button for each, the active pane first. A tab
without an agent session keeps its plain tooltip, and so does one that runs shefrd or tmux.

The card uses the size and delay limits of the [link tooltips](link-tooltips.md), and appears
after at least 0.4 seconds. The first hover on a WSL tab can take a little longer, because
Mullion has to ask WSL which session is running.

## Moving tabs to shefrd

With the shefrd integration on, right-click a tab and open **Move tab**:

- **To shefrd...** moves that tab.
- **All tabs to shefrd...** lists every tab of the window, so you can pick.

Choose an existing space or a new one, and whether the tabs become panes of one shefrd tab or
a tab each. Both are also in the command palette, as `moveTabToShefrd` and `moveAllTabsToShefrd`.

A running program cannot change terminals, so each session closes here and starts again there:

| The tab runs | In shefrd |
|---|---|
| Claude Code, or another agent with a saved conversation | The same conversation continues |
| An idle shell | A new shell in the same folder |
| An agent that is working | Not ticked. Moving it interrupts the turn |
| Another program | Not ticked. It stops, and its shell reopens |
| shefrd, tmux, screen or zellij | Stays |

Scrollback is not moved. No tab closes until its pane exists in shefrd. If shefrd runs in a WSL
distribution that is not your default one, name it in the integration's settings.

## Adding your own

Drop a folder containing an `integration.json` into the directory the Integrations page
names at the bottom of its list, and restart the Terminal. The manifest declares the
patterns it recognises, the settings and credentials it needs, the HTTP steps that fetch
data, and the fields, tabs and actions the card should show.

The full manifest reference — every key, with an annotated example — is in the repository's
`doc/link-previews-and-integrations.md`. It is developer documentation rather than a
user guide, which is why it is not reproduced here.

## See also

- [Link tooltips](link-tooltips.md) — the card integrations draw into, and the rules that
  decide which integration is asked.
- [Regular expressions](regular-expressions.md) — the patterns in *Detect in output*.
