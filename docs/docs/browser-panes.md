# Web pages and files in a pane

A web page, a PDF, a video, a 3D model or an SVG can sit next to your terminal, in a pane or in a tab
of its own.

## Web pages

Open the command palette and choose **Open browser pane** or **Open browser tab**. For a link in the
terminal, point at it and choose **… → Open in browser pane**. To have every click do that, go to
**Settings → Link Tooltip** and choose **Open in browser pane or viewer** for the click.

It is a browser for real work. You stay signed in, downloads and sound work, and your pages are there
again after a restart. Your other browsers don't share anything with it. The address box takes an
address or words to search for, and `localhost:3000` works too.

There is no shortcut until you add one:

```json
{ "command": { "action": "splitPane", "type": "browser", "url": "https://example.com" }, "keys": "ctrl+shift+b" }
```

## Files

Point at the path of a file in the terminal and press **Open in viewer**, the eye.

| Kind | Files |
|---|---|
| PDF | `.pdf`: select text, find, follow links |
| Video | `.mp4`, `.m4v`, `.webm`, `.mov`, `.mkv`, `.ogv` |
| 3D model | `.glb`, `.gltf`, `.obj`, `.stl` |
| SVG | `.svg`, with its animations |

Files on this PC and in WSL open this way. Those on a server don't.

## Keys

| Key | What it does |
|---|---|
| F6 | Back to the terminal |
| Ctrl+L | To the address box |
| Ctrl+F | Find in the page or the PDF |
| Alt+Left, Alt+Right | To the pane on that side. Without one: back and forward |
| F5 | Load the page or the file again |

Your own shortcuts, such as those for a new tab or the next pane, work in a page as they do in a
terminal.

## What is safe about it

- No program can open a page or a file this way. Only you can.
- A page can't open a file, and can't start another program unless you click a link to it.
- A file has no network, and nothing in it runs.
- **Clear browsing data** in the **…** menu of a page signs you out everywhere.
- A window with administrator rights shows neither.
