# Agents

What Mullion does for coding agents, such as Claude Code or Codex, that run in its tabs. The
settings are on their own page: **Settings → Agents**.

## Which agent is in which tab

A tab shows the icon of the agent that runs in it, instead of the icon of its profile. When the
agent ends, the profile's icon comes back.

**Agent icons** decides how it looks:

| Choice | `agentIcons` | |
|---|---|---|
| Brand colors | `"color"` | In the colors of the agent's maker |
| Monochrome | `"monochrome"` | In the color of the text on the tab |
| Off | `"off"` | The tab keeps the icon of its profile |

The page lists the agents Mullion knows. An agent is recognized by its program, or by the name it
gives when it reports a status. Mullion only looks at the programs in a pane when something in
that pane changes. In WSL it looks at most once a minute, so the icon can take a moment there. With
[shell integration](shell-integration.md) on, it goes away as soon as the agent ends.

For one that is not in the list, type the name of its program under **Other agents**. It gets a
robot, or the icon you add after an equals sign, which is an emoji or the path of an image. The name
of an agent from the list works too, to give it another icon. In `settings.json`:

```json
"moreAgents": ["my-agent", "other=🤖", "claude=C:/Pictures/claude.png"]
```

For agents with **Reopens its conversation** beside them, a pane comes back with the same
conversation when Mullion starts again. See [Session restore](session-restore.md).

## Pasting a picture

Copy a picture in a browser or with a capture tool and press `Ctrl+V`. Mullion saves it as a PNG file in
your temporary folder and pastes the path, which agents turn into the picture. In a WSL tab the path
is one that Linux knows. Files older than a week are deleted when you paste the next picture. To turn
it off, use **Interaction → Paste behavior → Paste a picture as a file** (`pasteImagesAsFiles`).

## While an agent works

**While an agent works** is either **Animated** or **Static**. Static is a mark that does not move:
quieter, and lighter over a remote desktop connection.

**Animation** has six to choose from: a ring, dots, bars, a pulse, an orbit, and the turning dots
that command line programs draw. In `settings.json` these are `workingIndicator` (`"animated"` or
`"static"`) and `workingAnimation` (`"ring"`, `"dots"`, `"bars"`, `"pulse"`, `"orbit"` or
`"braille"`).

This is also what other programs get that say they are busy. One that says how far along it is gets
a ring that fills up. When [Motion](window-behaviour.md) is off, nothing moves, whatever is chosen
here.

## What an agent can say

A program tells Mullion what it is doing with the escape sequence `OSC 7501`:

```
ESC ] 7501 ; state=working:app=claude-code ESC \
```

| `state` | On the tab |
|---|---|
| `working` | The mark chosen above. With `progress=40`, a ring that is filled for 40% |
| `blocked` | A question mark: it waits for you. `kind` can say what for: `permission`, `question` or `auth` |
| `done` | A check mark, until you look at the pane |
| `error` | An error mark, until you look at the pane |
| `idle` | Nothing, or a small clock when it goes on by itself |
| `clear` | Removes what was said before |

It can add why, with `detail`. The tooltip of the tab shows it:

| `detail` | With state | Tooltip |
|---|---|---|
| `scheduled` | `idle`, `done` | Scheduled |
| `listening` | `idle`, `done` | Listening |
| `waiting_on_agents` | `idle`, `done` | Waiting on agents |
| `waiting_for_you` | `idle` | Waiting for you |
| `asleep`, `held`, `exited` | `idle`, `done` | Asleep, Not started yet, Exited |
| `starting` | `working` | Starting |
| `backgrounded` | `working` | In the background |
| `permission`, `question`, `auth` | `blocked` | The same as `kind` |
| Any other name | Any | The name as it is |

An idle program that is scheduled, listening or waiting on agents goes on by itself, and its tab
has a small clock. `until` adds a time, in milliseconds since 1970, and `count` a number:
`detail=scheduled:until=1796901900000` becomes "Scheduled, 14:30", and
`detail=waiting_on_agents:count=3` becomes "Waiting on agents (3)".

It can add `app`, its own name, and `msg` and `title`, a text in base64. The text is in the
tooltip of the tab. With several panes in a tab, the tab shows the one that needs you most.

Try it in a Bash shell:

```bash
printf '\033]7501;state=blocked:kind=question\033\\'
```

A program can ask whether the terminal understands this by sending `ESC ] 7501 ; ? ESC \`. Mullion
answers with the same sequence. The format is the
[Program Status Protocol](https://www.superlogical.com/rex/docs/build/program-status).

Mullion also understands the older sequence for progress, `ESC ] 9 ; 4 ; 3 ESC \` for busy and
`ESC ] 9 ; 4 ; 0 ESC \` for not busy, which many programs send already.

**Show the status of an agent on its tab** turns `OSC 7501` off for all profiles
(`showProgramStatus`). A profile can have its own value.
