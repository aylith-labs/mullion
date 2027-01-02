# Pages and files in the output

A program prints, and a web page, a PDF, a video, a 3D model or a drawing appears between its lines
of text. It scrolls with them and can be clicked.

This is version 0 of an experiment. The messages that programs send **may change**.

## Trying it

```
node tools/place.mjs report.html
node tools/place.mjs https://example.com --rows 15
node tools/place.mjs film.mp4 --cols 60
```

`place.mjs` is one file without dependencies. It asks the terminal whether it can show things, prints
a line of text that stands in for the content, and places it. In a terminal that can't, the line
stays.

## What you see

- **A question first.** A strip over the terminal shows what it is, the whole address, and which
  computer the program says it runs on. Nothing loads before you press **Show**.
- **Files can be allowed for the pane** (**Show all files in this pane**) until it closes, because they
  have no network. A web address is asked about every time.
- After **Don't show**, the text stays where it is, and you can choose **Don't ask again in this pane**.
- **Rest the pointer on a page** to see what it is and a button that closes it. For a web page that is
  the address it is at now.
- **A link that leads out of a file asks too.** The strip shows the address, because the page chose it
  and can put what you typed into it.
- **Click in a page to use it.** The wheel scrolls the terminal until you do. F6, or a click on the
  text, leads back. **Move into the link card or the page in the output** (Ctrl+Shift+L) goes to the
  question or the page by key.
- **Settings > (profile) > Terminal Emulation > Show pages and files in the output**
  (`showPagesInOutput`) turns it off. Programs are then told so.

`clear` removes what is on screen. What scrolled away keeps its page until its line leaves the
scrollback. In a tab that moves to another window the page loads again, without a new question.

A page that has a dark look shows it when the terminal's background is dark, whatever Windows is set to.

## What a page may do

Anything that is printed can ask for a page: a log, a file from the internet, a program on another
machine. So it may do little.

| | A file, or a page that was sent | A web address |
|---|---|---|
| Asked about | Every time, or once for the pane | Every time |
| Network | None | From this computer: what any program here can reach. From another one: only addresses that are the same everywhere |
| Kept afterwards | Nothing | Nothing |

Neither gets downloads, windows, script dialogs, the camera, the microphone, the location,
notifications, the clipboard, a saved password or another program. You can copy from a page, and get
what you selected. They start without sound, until you
click in one. An administrator window shows none, and says so to programs that ask.

The name of the other machine is what the program says. Nobody can check it, and the question says so.

## Programs written for orzma

[orzma](https://github.com/not-elm/orzma) is a terminal whose programs show pages over their own text:
a Markdown viewer, a browser, and what people build with its library `ratatui_orzma`. They run in
Mullion as they are.

- Mullion asks once about each program, with its path, and remembers the yes until it closes. Such a
  program runs on this computer and can do more than its pages, so its pages can use the network.
- Every pane has `ORZMA_SOCK` and `ORZMA_TOKEN` in its environment. Behind the first is the control
  socket of orzma 0.6.1. The token says which pane a program is in. A program can only place, move and
  close its own pages.
- A page is there as long as its program is connected. Its logins are private and end with the pane.
- The page gets the wheel without a click, because the program doesn't print below it. F6 leads back
  here too, and keys that the program asked for go to the program.
- `showPagesInOutput` turns this off too, for new tabs. An administrator window doesn't have it.

What is different from orzma:

| | Here |
|---|---|
| Placing a page with an escape sequence (`Omount`) | Not read. The console layer of Windows drops it, so orzma's own library uses the socket on Windows |
| Programs in WSL or on another machine | Can't connect: a socket of Windows is not one there |
| A program in a shell that kept running while Mullion restarted | Has the address of the old one. A new tab has the right one |
| Keys that a program asks for | Compared by the letter on the key, not by its place |
| What a program draws over its page, as the help of `orzbrowser` | The page goes away while anything with a background is drawn there. In orzma a page lies below the text, here above it. Text without a background stays below the page |
| `orzma.call` in a frame of a page | Refused, because the answer goes to the page. `orzma.emit` works there |

## How it works

`inc/RichPlacement.h` reads the messages (OSC 6473) and keeps what was sent and where it goes. It has
no WinRT in it, and runs the protocol's own examples as tests. A placement hangs on a row of the text
buffer (`PageAnchor`), so it goes where the row goes: up, into the scrollback, or to another row when
the window gets narrower.

**Moving with the text.** The text is drawn by a thread of its own. XAML would move a page on the UI
thread, a moment later. So the render thread moves the pages too: right before it presents a frame, it
sets where each page is and which part shows (`InlinePages::Present`). Everything else happens on the UI
thread, and only when a page comes, goes, or leaves the view.

**Two browsers that can't reach what they shouldn't** (`InlinePage.cpp`):

- Files and pages that were sent run in one without a network: no name leads anywhere, and every
  connection goes to a port that nobody listens on. What they ask for is answered from memory. Calls
  between browsers (WebRTC) have a switch of their own, `--webrtc-ip-handling-policy`. Chromium knows
  it with `force-` in front as well, and WebView2 ignores that one without a word.
- Addresses from another machine run in one that reaches the network only through `PublicProxy`, a
  small proxy inside Mullion. It looks up the name, refuses what is private, on this computer or on
  the same network (`inc/NextDoor.h`: with IPv6 those look like any other address), and connects to
  the very address that it looked at. So a redirect, or a name that leads somewhere else
  the next time, changes nothing.

**Cost.** With nothing placed there is one comparison per frame. A page that scrolled out of view, or
is in a hidden tab, rests after two seconds. One that was erased stays for ten, so that a program that
clears the screen and draws it again gets its page back as it was. One below a full-screen program
stays as long as that runs. A program that places new pages all the time gets 24 browsers in ten
seconds, and the next ones wait.

**The clipboard** has no setting in WebView2. A script that runs before the page's own takes away
what writes to it (`noClipboard` in `InlinePage.cpp`).

## Measured

On 2 January 2027, on a display with 60 pictures a second. A page of 10 lines by 40 columns lay beside
a green field in the same lines of text, and pictures of the window were compared.

| Text that scrolls | Pictures with the page in another place than its text | On average |
|---|---|---|
| A line every 100 ms | 4 of 520 | 0.05 frames behind |
| A line every 50 ms | 8 of 512 | 0.05 frames behind |
| Three lines every 33 ms | 27 of 485 | 0.11 frames behind |
| A line every 16 ms | 128 of 488 | 0.25 frames behind |

It was never more than one step behind. So there is no still picture in place of the page while the
text moves. Waiting for the compositor before the text is presented was tried too. With a line every
16 ms the page was then a line ahead in 22 to 28 of 100 pictures, instead of a line behind in 23.

**How long the terminal takes to answer.** The question whether it can show anything, and the standard
question that every terminal answers (DA1), sent together 20 times:

| Where the program runs | Median | Slowest |
|---|---|---|
| WSL | 1.2 ms | 8.3 ms |
| PowerShell | 2.3 ms | 5.9 ms |
| Linux over SSH | 28 ms | 50 ms |

Both answers arrived together every time. The protocol has programs wait 250 ms after the standard one.

**Large files.** 4 MiB arrived in 0.3 s and 32 MiB in 1.7 s, whole, while the window was resized all the
time.

**Memory**, of Mullion and of the browsers that it starts:

| | Mullion | WebView2 |
|---|---|---|
| No page | 104 MB | None |
| 1 page | 105 MB | 157 MB |
| 12 pages in view | 109 MB | 463 MB |
| 12 pages in a hidden tab | 108 MB | 442 MB |

**As fast as before.** Without a page, 60 MB of text took 1.6 s before this was added, and it takes
1.6 s now. Going from one terminal tab to another took 16 to 19 ms before, and takes 18 to 19 ms now:
the middle of 50 switches, in four runs each. A tab with a page in its output shows it 28 ms after it was chosen, half
of the time, and 41 ms at most in 50 switches. The page was never loaded again.
