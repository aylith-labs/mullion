# Streamer mode

Share your screen or record it with passwords, tokens and keys shown as dots.

Turn it on at **Interaction → Streamer mode**, or with **Turn streamer mode on or off** in the command
palette. It covers every window and stays on until you turn it off, also after a restart. While it's
on, **Streamer mode** shows in the tab row; click that to turn it off.

> **It can't catch everything.** A secret that has no usual form and no telling name next to it looks
> like any other word. Don't rely on it for something that must not be seen.

## What it hides

- tokens that start in a known way, such as those of GitHub, GitLab, AWS, Slack, Stripe, npm and
  OpenAI, and JSON web tokens
- the value of anything called password, secret, token, API key, credential or similar: in a file of
  settings, in JSON, or as an option of a command
- `Authorization` headers, passwords in addresses, and private keys

It hides them in what a pane shows, and in link cards and the preview pane. Copying gives you the real
text. Not covered: tab titles, pictures, web pages in a preview, what you type into a field, notifications,
and a secret that a program cuts in two to fit its own frame.

## Your own patterns

Under **Also hide**, write one [regular expression](https://unicode-org.github.io/icu/userguide/strings/regexp.html)
per line. If it has a group, only what the group matches is hidden.

```json
"streamerModeHide": [
    "\\b\\d{3}-\\d{2}-\\d{4}\\b",
    "customer: (.+)"
]
```

## Show the keys you press

**Show pressed keys**, or `"streamerModeShowKeys": true`, writes them at the bottom of the pane, such as
`Ctrl+R` or `git status`.

A letter shows only once the program has shown it too. That keeps passwords out, because a program
that asks for one doesn't show what you type. It also leaves out the letters you press in programs
like vim, where they are commands.

## A key for it

```json
{ "keys": "ctrl+shift+f9", "id": "Terminal.ToggleStreamerMode" }
```
