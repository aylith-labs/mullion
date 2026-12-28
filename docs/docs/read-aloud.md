# Read aloud

Have a voice read what a command printed, or any text you select, while you look at something else.

1. Select text. To hear everything the last command printed, select nothing.
2. Right-click and choose **Read aloud**, or run **Read aloud, or stop reading** from the command
   palette.

**Stop reading** shows in the corner of the pane for as long as it talks. That button, the same
action again, and closing the pane all stop it. Only one pane reads at a time.

Without a selection, Mullion has to know where a command's output begins. See
[shell integration](shell-integration.md). The right-click menu needs **Display a menu on
right-click** in the profile's advanced settings.

Frames, rules and icons are left out, and a line that goes on in the next one is read as one
sentence.

## A key for it

It has no key until you give it one, at **Actions** or in `settings.json`:

```json
{ "keys": "ctrl+shift+f8", "id": "Terminal.ReadAloud" }
```

## Voice and speed

Choose them at **Interaction → Read aloud**. The voices are those of Windows, and each speaks one
language. Add more in Windows at **Settings → Time & language → Speech → Add voices**, then open
Mullion's settings again.

In `settings.json` they are `readAloudVoice`, the name of a voice such as `"Microsoft Zira"`, and
`readAloudSpeed`, from 0.5 to 6, where 1 is the usual speed.

The text never leaves your PC: these voices work without the internet.

If you use a screen reader such as Narrator, you don't need this. Mullion's panes work with it as
they are.
