# Vi keys

Move a cursor through everything a pane has printed, select, copy and search, without the mouse and
with the keys of vi.

Turn it on at **Interaction → Vi keys in mark mode**, or with `"viMode": true` in `settings.json`.
Then press `Ctrl+Shift+M`, the shortcut of mark mode, in any pane. A cursor of its own appears and
`VI` shows in the corner of the pane. `Esc` brings you back to the shell.

## The keys

A number before a key repeats it: `5j` goes down five lines.

| To move | Keys |
|---|---|
| By a character or a line | `h` `j` `k` `l`, or the arrow keys |
| By a word | `w` `b` `e`, and `W` `B` `E` for anything between spaces |
| In the line | `0` start, `^` first text, `$` end |
| To a character in the line | `f` `F` `t` `T` and the character, then `;` and `,` |
| By a paragraph | `{` `}` |
| On the screen | `H` top, `M` middle, `L` bottom |
| By a page | `Ctrl+D` `Ctrl+U` half, `Ctrl+F` `Ctrl+B` whole |
| To the start or end of everything | `gg` `G`. `12G` goes to line 12 |
| To the previous or next prompt | `[[` `]]`, with [shell integration](shell-integration.md) |
| To the next or previous link | `Tab` `Shift+Tab` |

| To do | Keys |
|---|---|
| Select characters, lines or a block | `v` `V` `Ctrl+V` |
| Go to the other end of the selection | `o` |
| Select everything | `Ctrl+A` |
| Copy, and go back to the shell | `y` or `Enter`. `yy` or `Y` copies the line |
| Search | `/` forwards, `?` backwards, then `Enter`. `n` and `N` repeat it |
| Open the link under the cursor | `gx` or `Ctrl+Enter` |
| Scroll the line to the top, middle or bottom | `zt` `zz` `zb` |
| Leave | `Esc`, `q` or `i`. The first one ends selecting, if you were |

`Ctrl` and `Alt` shortcuts that aren't in these tables do what they always do. A letter without a
meaning does nothing, and never reaches the shell.

## Your own keys

Write one per line at **Your own keys**: the keys, a space, and the action. In `settings.json` it is
a list:

```json
"viModeKeys": ["H lineStart", "L lineEnd", "gh lineStart", "<ctrl+e> down", "q none"]
```

They are added to the keys above, and win over them. `none` takes a key away.

Write a key that types nothing between `<` and `>`: `<esc>` `<enter>` `<tab>` `<space>`
`<backspace>` `<delete>` `<insert>` `<left>` `<right>` `<up>` `<down>` `<home>` `<end>` `<pageup>`
`<pagedown>`. The same goes for `<ctrl+…>`, `<alt+…>` and `<shift+…>`, in that order and in lower
case.

The actions are:

- **Move:** `left` `down` `up` `right` `nextWord` `previousWord` `wordEnd` `nextBigWord`
  `previousBigWord` `bigWordEnd` `lineStart` `textStart` `lineEnd` `top` `bottom` `screenTop`
  `screenMiddle` `screenBottom` `halfPageUp` `halfPageDown` `pageUp` `pageDown` `previousParagraph`
  `nextParagraph` `previousPrompt` `nextPrompt` `previousLink` `nextLink`
- **Find in the line:** `findForward` `findBackward` `tillForward` `tillBackward` `repeatFind`
  `repeatFindBackward`
- **Select and copy:** `select` `selectLines` `selectBlock` `otherEnd` `selectAll` `copy` `copyLine`
- **Search:** `search` `searchBackward` `nextMatch` `previousMatch`
- **Other:** `openLink` `scrollToTop` `scrollToMiddle` `scrollToBottom` `exit`
