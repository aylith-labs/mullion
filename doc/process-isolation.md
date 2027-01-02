# What runs in which process

All windows, tabs and shells of Mullion are in one process, so a fault in any part of it ends all of
them. This is a list of the parts that work on something Mullion did not write, or in code that isn't
ours, and of where each of them runs. Settings, and what is left of the shells after a crash, are not
in it: they have their own pages.

## The programs

| Program | What it is for | How many |
|---|---|---|
| `mullion.exe` | Windows, tabs, text, input, drawing | one |
| `OpenConsole.exe`, the shells | as in Windows Terminal | one or more for each tab |
| **`mullion-reader.exe`** | Opens what strangers made: pictures, PDF and Office files, web pages, shaders | none until there is something to read, at most 3 for each DLL that reads, none again after 30 seconds of rest |
| `msedgewebview2.exe` | Web pages and viewers | Edge's own, several |

## mullion-reader.exe

The code is in `src/cascadia/Reader`. `ReaderProtocol.h` says what goes over the pipe,
`ReaderClient.h` is Mullion's side, `Reader.h` and `ReaderXaml.h` are what the rest of Mullion calls.

**One item at a time.** Mullion sends a request of a fixed size and a handle: a file, or a block of
shared memory with the bytes. The reader answers with sizes first. Mullion checks them against what it
asked for (`IsSensible`: pixels have to be as many as the picture has, and anything else has a limit of 1 to
64 MB), makes a block of memory of exactly that size itself, and the reader fills it.
Nothing in an answer is a pointer, an offset or a length that is used before it was checked.

**What can go wrong, and what then happens:**

| The reader | Mullion |
|---|---|
| says that it can't read this | shows its usual "can't show this" |
| crashes, by an exception or a fail-fast | the same, and the next item gets a new reader |
| hangs | ends it after 10 seconds (20 for a PDF page, an Office file, a shader; 3 for the translation of a shader), or as soon as nobody wants the item any more: the tab is closed or moved, its connection is restarted |
| wants more than 1.25 GB of memory | doesn't get it, and the item is too large |
| answers with nonsense | ends it |
| can't be started | the same as for an item that can't be read. Nothing is read in Mullion instead, but a background picture is shown unchecked, as before. After three tries in a row nobody tries for a minute |

**No window waits for it.** The thread that reads the output of a tab waits for its pictures, and the thread
that draws a tab for its shaders. Whoever needs one of those threads to end (`PictureStop`,
`RenderingPayload::shutdownEvent`) takes the item back first. Everything else is done in the background, also
the translation of a shader: a tab is drawn without it until it is there.

While a picture is read, the terminal's lock is free, in the middle of a control sequence. That is enough for
everybody who only looks, or changes the size, the font or the selection. Whoever writes to the terminal or
resets it takes `ControlCore::_lockBetweenWrites`, which waits for the end of the sequence.

**Who gets one.** There are up to three in a DLL. One of them is kept for the pictures in terminals, where
text is waiting behind the picture, and cards and shaders share the other two.

**What it may do.** It has a token without privileges, at low integrity, with Administrators for deny
only: it can't write to the user's files or registry. It is in a job of its own that ends it
together with Mullion, limits its memory and lets it start no other program. No input method and no hook
gets into it. It is given the handles it needs and no others. Should Windows refuse to start it like that, it is
started as an ordinary program, in the same job, and the activity log says so.

It is *not* an AppContainer. That would also stop it from reading the user's files and from using the
network. But an AppContainer can only start from a folder that lets app packages read it, which
`WindowsApps` does and a portable folder doesn't, and Mullion would have to change the permissions of
a folder that isn't its own. Low integrity works in both. The risk that is left: code that takes over
the reader can read what the user can read.

**Each DLL has readers of its own** (`Microsoft.Terminal.Control`, `TerminalApp`, `UIMarkdown`,
`Settings.Model`), because they share no code that isn't WinRT. Usually there are one or two in all.

### Adding something to it

1. A new `Op` in `ReaderProtocol.h`, the function in `Items.h` and one of the `Read*.cpp` files, a line
   in `read()` in `mullion-reader.cpp`.
2. Call it on a background thread with `Mullion::Reader::ReadPixels`, `ReadBytes` or `ReadStrings`. Every
   outcome but `Ok` means: can't be shown.
3. Put it in the list in `ItemsThat()` in `ReaderTests.cpp`, which makes the reader crash, hang and talk
   nonsense for each `Op`.

## The audit

"Ended Mullion" is what the event log of the PC that Mullion is developed on, the git history and
[troubleshooting.md](troubleshooting.md) say, for the time until 2 January 2027.

### Moved

| Part | What it parses, and whose code does it | A fault before | Ended Mullion | Delay now |
|---|---|---|---|---|
| Pictures in the terminal: PNG, JPEG, GIF, BMP (kitty, iTerm2) | Any file a program prints. WIC | The end of everything. A decoder that hangs: the terminal's lock is taken, so the window hangs | no | see below |
| Pictures and PDF pages in the preview pane and in cards | Any file whose link the pointer rests on. WIC and its codecs, some of them from the Store; Windows.Data.Pdf | The end of everything | no | 14 ms for the first one, then under 2 ms |
| Word, Excel and PowerPoint files | OPC and XmlLite of Windows, our code around it | The end of everything | no | the same |
| The title, description and picture addresses of a web page | Our own code | The end of everything | no | the same |
| Pictures of web pages and services, avatars, page icons | WIC, and Direct2D for SVG | The end of everything | no | the same |
| Pictures in Markdown documents | the same | The end of everything | no | the same |
| The picture in place of a page between the lines | Any PNG that a program sends. WIC, in XAML | The end of everything | no | the same |
| Icons for profiles and buttons that come from the web | WIC. Read once by the reader before they are kept on the disk. XAML reads them again in Mullion | The end of everything, at each start | no | none: it happens after the download |
| Background pictures | the same, once for each version of a file | The end of everything, at each start | no | until the reader is through with it, before the picture appears. The tab doesn't wait |
| GLSL shaders | glslang and SPIRV-Cross | The end of everything, at each start | no | the same |
| HLSL shaders, and the picture for one | FXC (`d3dcompiler_47.dll`), WIC | The end of everything, at each start | no | the same |

An animation is the exception: the reader decodes all of its frames once, and if it gets through them in 4
seconds, XAML plays the file in Mullion. Otherwise only the first frame is shown, as the reader has drawn it.

WebP, AVIF and HEIC are decoded by packages from the Store, if they are installed. They work in the reader, with
its few rights, as they did in Mullion.

### Checked, and it stays

| Part | Why |
|---|---|
| Sixel, raw kitty pixels, the parser for control sequences | Our own code with checks for every index, and fuzzed upstream. They are part of the stream of text: each would wait for another process. Upstream's crashes in sixel (#17947, #20149, #20548) are fixed here |
| Typing, scrolling, laying out text (DirectWrite) | A delay would be noticed. Font files are chosen by the user |
| RetroArch presets (librashader) | It compiles a preset on a thread of its own with the graphics device that draws, for seconds, so a trial in the reader would double that. A preset that is wrong gives an error. One that crashes librashader ends Mullion, once: see "A shader that ends Mullion". Only the user can choose one, and there has been no such crash |
| Icons from files and programs (`SHDefExtractIcon`, WIC) | They come from programs that are installed, and are needed before the first window is drawn |
| Fetching pages (WinHTTP) | Part of Windows, and used by everything in it. The address rules are ours and tested. What arrives is parsed in the reader |
| Answers of services (Windows.Data.Json), what the integrations say about them | They come from servers the user has set up. The parser throws for what it can't read, and every caller has a handler for that |
| Markdown (cmark) | Fuzzed by many, no memory of its own to manage for us, and its tree is needed to make XAML of it |
| Patterns of the user (ICU) | Each match has a limit for its time and its stack, set in one place (`til/regex.h`) |
| The control pipe | JSON with a limit for the length and the depth, only from the same user, with tests of its own |
| Reading the command line of a shell (`PaneSessionCapture.cpp`, `ProcessCapture`) | `ReadProcessMemory` fails for a bad address instead of faulting, and each length is checked |
| The update check | One JSON file from GitHub |
| Reading aloud | The speech engine of Windows gets plain text, and only when the user asks for it |

### Not solved

- **File dialogs** load the shell extensions of other programs into Mullion. Only a process of its own
  for the dialog would help, and it would be one for a dialog that is opened a few times a year.
- **Input methods, screen readers and overlays** put DLLs into every process with a window. So they are
  in `mullion.exe` as well.
- **A shader that never ends, on a PC without a graphics card.** If Direct3D 11 is chosen in the settings,
  the processor runs it (WARP), on threads that the rest of the window needs for drawing too. A graphics
  card would be reset after two seconds, but WARP never gives up, so the window hangs until Mullion is ended.
  Without that setting such a PC gets Direct2D, which has no shaders.
- **The graphics driver**: see below. It is the one part on this page that has ended Mullion.

## WebView2

Pages are in Edge's own processes. What is left is to notice when those end (`ProcessFailed`):

| Where | When the browser or the page ends |
|---|---|
| Browser panes and viewers (`BrowserView.cpp`) | The pane says so and has a button to load it again. A viewer that hangs is stopped |
| A page in a card, or an integration's page in the preview pane (`WebEmbedHost.cpp`) | The card says that it can't show the page; the preview pane goes back to what it knows about the link. The next page starts a new browser. Before, nothing noticed it, and the browser that had ended was asked for the next page as well |
| A page between the lines (`InlinePage.cpp`) | Its picture or its text is there instead. If the browser ended, the next page gets a new one |
| `HyperlinkHtmlHost` | Nothing makes one. Only its way to find WebView2 is used |

## The graphics driver

The driver of the graphics card is a DLL in our process. On 28 December 2026 `nvwgf2umx.dll` (NVIDIA
32.0.16.1088) ended a test copy with a fail-fast, which no handler can stop. It was before there were
shader presets, and Windows had no reset of the driver in its log at that time.

What is there for everything short of that:

- **The device is lost** (a driver update, a reset after a hang, a remote session): `AtlasEngine::Present`
  makes a new one and draws again.
- **A shader that hangs the card loses each new device as well.** Nothing ended
  that, and Windows waits two seconds each time before it resets the card. Now a shader is left out, with a
  message, when the device was lost three times in a minute after it had drawn (`DeviceLosses.h`). All panes are
  counted together, and ten panes that lose their devices in the same reset are one loss. A device that is
  lost without a shader doesn't count, nor does one that is gone again within a second, as it is while a driver
  starts.
- **A shader that doesn't compile** is left out, with a message. One that takes the compiler down is
  remembered for as long as Mullion runs, and one that takes too long for ten minutes, so the other panes don't
  wait for it again.
- **Anything else that fails** six times in a row leads to Direct2D with the processor, and if that
  fails, to a message with a button (#19636). The graphics card is tried again after a minute, ten minutes
  and an hour, and whenever the settings are loaded.

### A shader that ends Mullion

A shader and a preset are settings. So one that ends Mullion, in librashader or in the driver, would do it at
each start. While one is tried, there is a note about it in the folder `ShaderTrials` beside the settings
(`ShaderTrials.h`): which file, as it was then, and which build. The note goes away once the shader has drawn for
three seconds, and when its tab is closed. If it is still there at the next start, that shader is left out, and
the message says why. It is tried again when the file changes, with another build, and when somebody turns
the effects off and on again ("Toggle terminal visual effects").

It covers every kind of shader, but no pictures: the reader has read each of them before Mullion does.

### What a process of its own for drawing would take

Worth it only for a fail-fast in the driver. What speaks for it: the swap chain already hangs on a
composition surface handle (`DCompositionCreateSurfaceHandle`), and another process can draw into one. XAML
would not notice.

What has to be done:

1. **Cut `AtlasEngine` in two.** The first half (`AtlasEngine.cpp`, `AtlasEngine.api.cpp`) turns text into
   glyphs, and stays. The second (`AtlasEngine.r.cpp`, `BackendD3D`, `BackendD2D`, the shaders, about half of 12,500 lines)
   moves. They meet in one struct, `RenderingPayload`, which is a good place for a cut.
2. **Send `RenderingPayload` for each frame.** Colors and glyph numbers are plain arrays, and fit in shared
   memory with two buffers. Everything else is not plain: `IDWriteFontFace` has to be sent as a font file with
   its index, axes and simulations, and found again there, also for fonts that come with Mullion; pictures
   (`GraphicsImage`) would be in both processes or in shared memory from the start; glyphs that programs drew,
   the soft font and the shaders' files too.
3. **Keep the order of things.** The renderer waits for the frame before it starts on the next one
   (`WaitUntilCanRender`). This has to go through the other process, without a wait of its own at each step.
4. **Start again.** When the process ends, each pane needs a new swap chain, a full frame, its pictures and
   shaders again, and a rule for a driver that crashes at once again (Direct2D with the processor in
   `mullion.exe`).
5. **Measure.** A frame would cross two process borders. Today a key is on the screen within the next frame,
   and the memory that the driver takes for a device is counted once; there would be one more process with one.

It touches nearly every file that upstream changes in `renderer/atlas`, so each merge would hurt. With one
crash of a test copy on record, the restart after a crash is the better answer for now.

## How it is tested

- `ReaderTests.cpp` in the [fast tests](../tools/Run-FastTests.ps1) starts the real program: every kind of item
  crashes, fails fast, hangs, talks nonsense and takes all memory on purpose, and the next one is read.
  `MULLION_READER_TEST` has to be set for that, and the item has to have `mullion-reader:crash` or so in it.
- `.github/workflows/process-check.yml` does it in the whole app on a desktop that nobody uses: pictures in
  the terminal, cards, backgrounds, shaders, the browser behind a page, a graphics device that is lost, and some
  of it again in an installed package. It also measures this build against the newest one of `main`, where the
  same tests fail: there the pictures and pages that should take the reader down are simply shown.
- `tools/process-check/frozen.ps1` asks the window again and again for an answer while a picture or a shader hangs:
  a tab opens, closes and moves, Settings open, a connection is restarted, a window closes whose programs go on.
  The answer may take half a second longer than with a reader that doesn't hang. The restart is also done with each
  piece of memory on a page of its own (page heap), so that using one that was freed ends Mullion every time.
- `DeviceLossesTests.cpp` has the rule for shaders that hang the card, and `ShaderTrialsTests.cpp` the one for the
  notes. Windows can't take the device away on a PC without a card (`D3DKMTEscape` says that it isn't supported), so
  in the whole app the test asks for it: `MULLION_SHADER_TEST` is how often a shader has lost the device, or `end`
  for one that ends Mullion. With a card, `dxcap -forcetdr` does the first for real.
- Windows Server has none of the packages for WebP, AVIF and HEIC. `ReaderTests.cpp` reads one of each where they are
  there, and says so where they aren't. The process check fetches those for WebP and AVIF from the Store. The one for
  HEIC costs something, so that was only read on a PC that has it.

## What it costs

Measured on a GitHub runner (4 cores, no graphics card) on 2 January 2027, the middle of seven starts of
each build in turn:

| | before | after |
|---|---|---|
| From the start to the first prompt | 494 ms | 480 ms |
| 20 MB of plain text with colors | 15.35 s | 15.36 s |
| Private memory of `mullion.exe` | 19 MB | 19 MB |
| First picture in the terminal (640 × 480, PNG) | 6.5 ms | 16.5 ms, with the start of the reader |
| Each picture after that | 2.5 ms | 3.7 ms |
| 100 pictures | 120 ms | 226 ms |
| The reader, after those pictures | | 2 MB of its own, 10 MB in all |

On a slower runner the first picture took 22 ms instead of 8 and the 100 took 312 ms instead of 173, and the
start and the text again didn't change.

From the fast tests, which start the reader without the rest of Mullion: a 3840 × 2160 picture takes 38 ms
instead of 11 ms, the first page of a PDF 25 ms, and the next good item after a crash 12 to 14 ms. With a PDF
the reader has 14 MB of its own, 30 MB in all.
