# Viewers

A PDF, a video, a 3D model or an SVG in a pane next to the terminal.

| Kind | Files | In it |
|---|---|---|
| PDF | `.pdf` | Select and copy text, find, links, passwords |
| Video | `.mp4`, `.m4v`, `.webm`, `.mov`, `.mkv`, `.ogv` | What Edge plays. Other formats say so |
| 3D model | `.glb`, `.gltf`, `.obj`, `.stl` | Turn, zoom, move, play its animation |
| SVG | `.svg` | Its animations run. Zoom, move, light or dark behind it |

## Opening one

Hover the path in the terminal, open the card, and click **Open in viewer** (the eye). For every
click on such a path, choose **Open in browser pane or viewer** in Settings > Link tooltip.

A tab shows its files in one viewer pane. The pane is there again after a restart. Files on another
machine, over SSH or on a network share, don't open in one.

## Keys

| Key | What it does |
|---|---|
| F6 | Back to the terminal |
| F5, Ctrl+R | Read the file again |
| Ctrl+F | In a PDF: find. Enter and Shift+Enter go through the matches, Esc closes |
| Ctrl+Plus, Ctrl+Minus, Ctrl+0, Ctrl+wheel | Zoom |
| Arrow keys | Scroll a PDF, turn a model, move a drawing that is larger than the pane |
| Shift+arrow keys | Move a model |
| Space | Play or pause a video |

## Why a file can't do harm

- The pages come with Mullion ([`viewers/`](../viewers/README.md)) and have no network. Every request
  they make is answered by Mullion, which hands out those pages, the one file, and for `.gltf` and
  `.obj` the parts beside it. Everything else is refused.
- Nothing in a file runs: no script in a PDF or an SVG. A link in a PDF opens as a link in the
  terminal does.
- A viewer keeps nothing, asks for no permission, downloads nothing and opens no window.
- Only a person opens one. No program in a terminal, `mullion://` link or
  [control pipe](control-pipe.md) request can.
- An administrator window shows none.

## How it works

The pane is the one of the [browser pane](browser-pane.md) without its toolbar. `BrowserView::OpenFile`
makes its WebView2 a viewer: another profile, which is InPrivate, and `ViewerFiles` in place of a
server. `inc/ViewerInput.h` decides which files there is a viewer for and what a page may ask for; it
is tested in `ViewerInputTests.cpp`, and the pages in `tools/test-viewers.mjs`.
