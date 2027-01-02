# Browser pane

A web page in a pane or a tab, next to the terminal. It is a browser for real work: you stay
signed in, it downloads and plays sound, and it is there again after a restart.

## Opening one

| From | How |
|---|---|
| The command palette | **Open browser pane** or **Open browser tab** |
| A link in the terminal | Hover it, then **…** > **Open in browser pane** |
| Every click on a link | Settings > Link tooltip, and choose **Open in browser pane or viewer** for the click |
| A key of your own | `{ "command": { "action": "splitPane", "type": "browser", "url": "https://example.com" }, "keys": "ctrl+shift+b" }`, or `newTab` for a tab |

There is no key for it by default. A tab shows the links you open from it in one browser pane, and
Back leads to the one before.

The address box takes an address or words to search for. `example.com` opens over https, and a
machine nearby (`localhost:3000`, `10.0.0.5`, `nas.local`) over http. Words go to the search engine
in `searchWebDefaultQueryUrl`.

## Keys

| Key | What it does |
|---|---|
| F6 | Back to the terminal: the last one you used in this tab, or else the last tab with one |
| Ctrl+L, Alt+D | To the address box |
| Ctrl+F | Find in the page. Enter and Shift+Enter, or F3 and Shift+F3, go through the matches |
| Alt+Left, Alt+Right | To the pane on that side. Without one: back and forward |
| Esc | In the address box or the find bar: back to the page |

Mullion's own shortcuts work in a page as they do in a terminal: a new tab, moving between panes,
the command palette. Those about a terminal's text are left to the page, so Ctrl+C copies what you
selected there and Ctrl+Plus makes the page larger.

## What a page may do

- It sees `http` and `https` only. A file, or a page of the browser's own (`edge://`), does not open.
  For a PDF, a video, a 3D model or an SVG there are [viewers](viewers.md).
- It can't start another program by itself. A link that you click (`vscode:`) asks first, except
  for `mailto:`, which opens your mail program.
- A window it opens becomes a new Mullion tab. One it opens by itself is refused.
- All browser panes share one profile, which nothing else uses. The pages that link cards show have
  another one, which forgets everything.
- **Clear browsing data** in the **…** menu signs you out of every site in browser panes.
- There is no automation: no debugging port, and no way for a program in a terminal, the
  [control pipe](control-pipe.md) or a `mullion://` link to open a page.
- An administrator window shows no pages, because they would run with its rights.

## How it works

`WebViewSurface` (TerminalControl) puts a WebView2 into a XAML element without a window of its own
(visual hosting), so that Mullion's menus and dialogs are drawn over it. It passes on the pointer and
tells WebView2 where the element is. `BrowserView` is the page on top of that: navigation, finding,
keys, focus, the profile. `BrowserPaneContent` (TerminalApp) is the toolbar around it, and
`TerminalPage.Browser.cpp` is what the window does with one. `inc/BrowserInput.h` decides what an
address, a link and a key mean; it has no WinRT in it and is tested in `BrowserInputTests.cpp`.

Three things have to be right for the keyboard:

- **XAML doesn't know that a page has the focus.** The pane's `PageArea` has XAML's focus for it, and
  gives the page the keyboard once it has. When XAML moves its focus somewhere else, the pane takes
  the keyboard back from the page, or the page would keep it.
- **A page waits while its keys are looked at.** `AcceleratorKeyPressed` comes before the page gets
  the key, and answers at once. What the key does happens after that, because an action may close the
  page. `AllowHostInputProcessing` does nothing with visual hosting.
- **A press waits until the page has the keyboard.** On every press XAML takes the keyboard to a
  window of its own, for about 2 ms. A list (`<select>`) that the press opened would close again.
  `WebViewSurface` therefore gives the page the keyboard first and the press after that.

The profile is in `LocalState\WebView2` of the package, or in `settings\WebView2` of the portable
build.

## Measured

On 2 January 2027, with a window of 130 by 32 characters on a 150 % display, a page that says when it
draws, and WebView2's own processes counted.

| | |
|---|---|
| From a terminal tab to a page that is open, 50 times | The page draws after 17.9 ms (median), 23.7 ms at the slowest |
| From one terminal tab to another, for comparison | Mullion answers after 14.0 ms (median), 20.2 ms at the slowest |
| Times the page was loaded meanwhile | 1 |
| Memory with no page | 85 MB |
| With one page | 87 MB, and 191 MB in WebView2 |
| With five pages | 92 MB, and 313 MB in WebView2 |

A page in a tab that is not shown stays alive and draws nothing. Also checked: typing Japanese through
an input method, in a page and in the address box, and a page on another machine's localhost through
an SSH forward.
