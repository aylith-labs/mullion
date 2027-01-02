# Viewers

The pages that show a PDF, a 3D model, a video or an SVG in a Mullion pane. They are plain
HTML, CSS and JavaScript without a build step, and the same folder is used on Windows
(WebView2), on the Mac (WKWebView) and on Linux (WebKit).

| Folder | Shows | With |
|---|---|---|
| `pdf/` | PDF: select, find, links, passwords | pdf.js |
| `3d/` | glTF and GLB, OBJ, STL | three.js |
| `video/` | what the web view itself plays; on Linux up to 500 MB, because it is read whole there | nothing |
| `svg/` | SVG with its animations | nothing |

## What the app does

- It opens `viewers/<kind>/index.html?src=<address>&name=<file name>&theme=dark|light`. `src` is
  relative to that page. Addresses with a scheme or a host are refused. `name` can be left out.
  Mullion does that, and calls the file `open.pdf` in `src`: SmartScreen may look up the
  addresses that a WebView2 goes to, and what your files are called is nobody's business.
- It serves these files and the one that was opened, answers byte-range requests (a video and a
  long PDF need them), and blocks everything else. A 3D model may be made of several files, so
  for `.gltf` and `.obj` it also serves what lies beside it.
- It sets the right content types: `text/javascript` for `.js` and `.mjs`, `application/wasm`
  for `.wasm`. Without them nothing starts.
- It talks to the page through [`host.js`](host.js), which lists every message. On the Mac the
  app calls `fromApp({ type: "theme", value: "light" })`; on Windows it posts the same object.

## Rules for these pages

- **Files are not trusted.** A broken or hostile file ends in one plain sentence. Nothing in a
  file runs: pdf.js gets no scripting, an SVG is an `<img>`.
- **No network.** The content security policy in each page allows its own files only. A link is
  handed to the app, which opens it somewhere else.
- **Relative addresses only**, because each app serves the folder under an address of its own.
- Light and dark, and no picture of a control that doesn't work yet.

## Checking a change

```
node tools/test-viewers.mjs --shots <folder>
```

It makes good, broken and hostile files, opens all of them in a headless Edge and writes
pictures in both themes. Nothing appears on the screen.

## Libraries

Copied unchanged from the packages on npm, and only the files that are used.

| Library | Version | License | In |
|---|---|---|---|
| [pdf.js](https://github.com/mozilla/pdf.js) (`pdfjs-dist`, the `legacy` build) | 6.5.438 | Apache 2.0, `pdf/pdfjs/LICENSE` | `pdf/pdfjs/` |
| its fonts (Foxit, Liberation) | with pdf.js | `standard_fonts/LICENSE_*` | `pdf/pdfjs/standard_fonts/` |
| its decoders (OpenJPEG, JBIG2, qcms) | with pdf.js | `wasm/LICENSE_*` | `pdf/pdfjs/wasm/` |
| [three.js](https://github.com/mrdoob/three.js) | 0.188.0 | MIT, `3d/three/LICENSE` | `3d/three/` |
| Draco decoder | with three.js | Apache 2.0 | `3d/three/addons/libs/draco/` |
| meshoptimizer decoder | 1.3, with three.js | MIT | `3d/three/addons/libs/` |

The `legacy` build of pdf.js is there for the web view of older macOS versions. The 3D page
needs Safari 16.4, the first with import maps. The inline
`importmap` in `3d/index.html` is allowed by its hash, so a change to it needs a new hash.
