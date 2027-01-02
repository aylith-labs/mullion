// Long-form documentation, keyed by the ids in features.js.
//
// Kept separate from the catalogue on purpose: features.js is generated from
// git and stays machine-checkable, while everything here is written by hand and
// changes for editorial reasons rather than because a commit landed.
//
// Shape:
//   problem   why the feature exists — what goes wrong without it
//   how       what it actually does, in enough detail to be checkable
//   steps     a walkthrough someone can follow in their own build
//   settings  the settings.json keys involved, with real defaults
//   media     a list of:
//             { base, caption } — a screenshot, media/<base>-light.png and
//               media/<base>-dark.png, or -.mp4 for kind: "video"
//             { kind: "compare", before, after, caption, aligned?, frame? } —
//               upstream beside Mullion (compare.js). aligned: true only when the
//               two shots line up pixel for pixel; frame: "square" drops the
//               rounded frame for a shot whose corners are the point
//             { kind: "evidence", caption, columns, source?, note?, before?, after } —
//               text evidence (a UIA tree, a CI run) as a real table, never a
//               picture of one (compare.js)
//   upstream  what Microsoft did about it, where that is known
window.FEATURE_DETAILS = {

  "inline-pages": {
    problem:
      "A tool can only print text. The report it made, the chart, the video of the failed test or the part you are about to print is somewhere else, and its output ends with a path. Pictures in a terminal helped, but a picture doesn’t scroll, play or turn.",
    how:
      "A program places the real thing between its lines of text, and it stays there: it scrolls with them, goes into the scrollback, and is gone after <code>clear</code>. A PDF has its pages and its search, a video plays, a 3D model turns, and a page works as a page. You are asked before anything is shown. The question names what it is, the whole web address, and the computer that the program says it runs on. A file gets no network. A page from another machine can only reach addresses that are the same for everybody, never your own computer or your network. Click in it to use it, and press <code>F6</code> to go back to the text. The program sends all of it through the terminal, so it works over SSH too. This is an experiment: the messages that programs send are at version 0 and may change.",
    steps: [
      "Save <a href=\"https://github.com/aylith-labs/mullion/blob/main/tools/place.mjs\">place.mjs</a>, one file that needs Node and nothing else.",
      "Run <code>node place.mjs report.pdf</code>, or give it a video, a 3D model, an SVG, an HTML file or a web address.",
      "Read the question and press <strong>Show</strong>.",
      "Scroll: it moves with the text. Click in it to use it, and press <code>F6</code> to go back.",
      "Rest the pointer on it and press the ✕ to close it.",
    ],
    settings: [
      { key: "showPagesInOutput", def: "true", note: "Set per profile. When it is off, programs are told that nothing can be shown, and print text." },
    ],
    media: [
      { base: "inline-report", caption: "A test run prints its report, and the report is there: a page between two lines of text." },
      { base: "inline-pdf", caption: "A PDF in the output. Scroll its pages, search it or copy from it." },
      { base: "inline-model", caption: "A 3D model that a program has just written. Drag to turn it." },
      { base: "inline-question", caption: "The question before a web page is shown, with the whole address and where the request comes from." },
      {
        kind: "evidence",
        caption: "What a program can put between its lines of text.",
        columns: ["Content", "In the output"],
        before: { label: "Windows Terminal (upstream)", rows: [["Text", "Yes"], ["A picture (Sixel)", "Yes"], ["A page, a PDF, a video, a 3D model", "No"]] },
        after: { label: "Mullion", rows: [["Text", "Yes"], ["A picture (Sixel)", "Yes"], ["A web page or an HTML file", "Live, and it can be clicked"], ["PDF", "Its pages, with finding and copying"], ["Video: .mp4, .webm", "Plays"], ["3D model: .glb, .obj, .stl", "Turns"], ["SVG", "With its animations"]] },
      },
    ],
    notes: [
      "A web address is asked about every time. Files can be allowed for the pane until it closes.",
      "They can’t download, open windows, use the camera or the clipboard, or keep anything. They are silent until you click in one.",
      "A window with administrator rights shows none.",
      "A terminal that doesn’t know these messages shows the text that the program printed for them.",
      "It needs WebView2, which is part of Windows 11.",
      "How it works, and the numbers, are in <a href=\"https://github.com/aylith-labs/mullion/blob/main/doc/inline-pages.md\">doc/inline-pages.md</a>.",
    ],
    upstream: "Windows Terminal shows text and Sixel pictures.",
  },

  "browser-pane": {
    problem:
      "Half of what you need while you work in a terminal is a web page: the docs, a pull request, the site your dev server serves. It sits in another window, so you switch back and forth, or arrange two programs on one screen and do it again tomorrow.",
    how:
      "A pane can hold a web page as it can hold a shell. It has an address box, back, forward, reload and find, and it is a browser for real work: it keeps you signed in, downloads, plays sound and takes an input method. The page is part of the window, so menus and the command palette are drawn over it, and it splits, moves, zooms and closes like every pane. Mullion’s shortcuts work in a page too. Those about text, such as <code>Ctrl+C</code>, go to the page. Links that you open from a terminal tab share one browser pane in that tab. A page in a tab you aren’t looking at stays loaded and stops drawing, so going back to it shows it at once.",
    steps: [
      "Choose <strong>Browser</strong> in the menu of the new tab button. For a pane beside the shell, open the command palette with <code>Ctrl+Shift+P</code> and choose <strong>Open browser pane</strong>.",
      "Type an address, or words to search for. <code>localhost:3000</code> works too.",
      "Press <code>F6</code> to go back to the terminal, and use your shortcut for the next pane to return to the page.",
      "Print a link in the terminal, point at it, and choose <strong>Open in browser pane</strong> in the … menu.",
    ],
    settings: [
      { key: "hyperlink.primaryAction", def: "\"open\"", note: "<code>browserPane</code> opens every link you click in the browser pane." },
      { key: "searchWebDefaultQueryUrl", def: "\"https://www.google.com/search?q=%s\"", note: "Where words typed in the address box are searched for." },
    ],
    media: [
      { base: "browser-pane", caption: "A web page in a pane, next to the shell it belongs to." },
      {
        kind: "evidence",
        caption: "Where a web page opens.",
        columns: ["You", "It opens"],
        before: { label: "Windows Terminal (upstream)", rows: [["Open a link", "In your browser, in another window"], ["Split a pane", "A shell"]] },
        after: { label: "Mullion", rows: [["Open a link", "In your browser, or in a pane beside the shell"], ["Split a pane", "A shell, or a web page"], ["Start Mullion again", "The same page, in the same place"]] },
      },
      {
        kind: "evidence",
        caption: "Time from choosing the tab of a page until the page is on screen, in 50 quick switches between a terminal tab and a browser tab.",
        columns: ["Switch", "Time"],
        after: { label: "Mullion", rows: [["Half of them took less than", "18 ms"], ["The slowest", "24 ms"], ["Times the page was loaded again", "0"]] },
        note: "On one PC, on 2 January 2027, with a page that says when it draws. A screen at 60 Hz shows a new picture every 17 ms.",
      },
    ],
    notes: [
      "There is no shortcut for it until you add one: <code>{ \"action\": \"splitPane\", \"type\": \"browser\", \"url\": \"https://example.com\" }</code>.",
      "No program can open a page: not one in a terminal, not through the control pipe, and not a <code>mullion://</code> link. There is no debugging port.",
      "A page can’t open files of this PC. Only a link that you click can start another program.",
      "All browser panes share one profile, apart from your other browsers and from the pages that link cards show. <strong>Clear browsing data</strong> is in the … menu.",
      "A window with administrator rights shows no pages.",
      "One page takes about 190 MB of memory, and five take about 310 MB: they share one browser engine.",
      "It needs WebView2, which is part of Windows 11.",
    ],
    upstream: "Windows Terminal has no pane for web pages.",
  },

  "file-viewers": {
    problem:
      "A tool writes a report as PDF, a recording of a test, a part to print or a chart as SVG, and says where it is. To see it you leave the terminal for three different programs, and over WSL you first work out what Windows calls that path.",
    how:
      "The card of such a path has a button with an eye, <strong>Open in viewer</strong>. It opens the whole file in a pane. A PDF has its pages, text you can select and search, and links that work. A video plays and jumps to any place without being read first. A 3D model turns, zooms and plays its animation. An SVG moves as it was made to, where a picture of it would stand still. A tab shows its files in one pane, and the file is there again after a restart. The viewers are pages that come with Mullion: nothing is fetched, and nothing is sent.",
    steps: [
      "Print the path of a PDF, a video, a 3D model or an SVG, for example with <code>dir /b *.pdf</code>.",
      "Point at it and press the eye.",
      "In a PDF, press <code>Ctrl+F</code> to find text. In a model, drag to turn it.",
      "Press <code>F6</code> to go back to the terminal, and <code>F5</code> to read the file again after it changed.",
    ],
    settings: [
      { key: "hyperlink.primaryAction", def: "\"open\"", note: "<code>browserPane</code> opens such a file in its viewer with a click on the path." },
    ],
    media: [
      { base: "viewer-pdf", caption: "A PDF next to the shell. Select text in it, or search it." },
      { base: "viewer-3d", caption: "A 3D model. Drag to turn it." },
      {
        kind: "evidence",
        caption: "What a click on the path opens.",
        columns: ["File", "Opens"],
        before: { label: "Windows Terminal (upstream)", rows: [["Any of them", "Nothing: a path is not a link there"]] },
        after: { label: "Mullion", rows: [[".pdf", "Pages, with selecting, finding and links"], [".mp4, .m4v, .webm, .mov, .mkv, .ogv", "The video, as far as Edge plays its format"], [".glb, .gltf, .obj, .stl", "The model, lit and ready to turn"], [".svg", "The drawing, with its animations"]] },
      },
    ],
    notes: [
      "The page that shows a file has no network and gets only that file. Scripts in a PDF or an SVG don’t run.",
      "A link in a PDF opens as a link in the terminal does.",
      "Files on a server, over SSH or a network share, don’t open in a viewer.",
      "PDFs are drawn by <a href=\"https://mozilla.github.io/pdf.js/\">pdf.js</a> and models by <a href=\"https://threejs.org\">three.js</a>, both part of the download.",
    ],
    upstream: "Windows Terminal shows no files.",
  },

  "web-content": {
    problem:
      "Tools and agents print links to what they made: a report in Markdown, a chart, a page with the results, often on a small server on your own PC. The card showed a name and a size for the file, and a title for the page. To see what was in it you had to leave the terminal.",
    how:
      "The card now shows what is behind the address. Markdown is formatted and has its raw text beside it. Text, code and JSON are shown as they are, with colours, and a picture is the picture. A page has a tab <strong>Page</strong> with the page itself, which you can scroll and use. A page on the internet loads when you press that tab. One on your own network asks once, then opens as the page, and <strong>Always for</strong> its host stops the question. The page runs in a browser of its own: it starts without cookies, keeps nothing, and can't download, sign in, ask for permissions or make a sound.",
    steps: [
      "Print the address of a Markdown file or a picture on the web and point at it. The card opens with its content.",
      "Point at the address of a page on your own PC or network. The line says <strong>On your network</strong>. Press <strong>Show page details</strong>, or the arrow beside it and <strong>Always for</strong> the host.",
      "Press <strong>Details</strong> for its title and description, and <strong>Page</strong> to go back.",
      "Press <strong>Show in pane</strong> to keep it beside the terminal.",
    ],
    settings: [
      { key: "hyperlink.webDetails", def: "\"always\"", note: "always, ask or never: whether an address is read when you point at it. One on your own network asks first either way." },
      { key: "hyperlink.webDetailsSites", def: "[]", note: "Hosts that never ask. One on your own network is <code>network:nas.lan</code>." },
    ],
    media: [
      { base: "web-content-page", caption: "The report of a test run on a server on this PC. Page shows the page itself, in the theme of Mullion, and Details its title and address." },
      { base: "web-content-markdown", caption: "A Markdown file behind an address, formatted. Raw text shows it as it was written." },
      {
        kind: "evidence",
        caption: "What pointing at each address shows. Upstream shows the address for all of them.",
        columns: ["Address of", "Shown"],
        before: { label: "Windows Terminal (upstream)", rows: [["A Markdown file", "The address"], ["A picture", "The address"], ["A web page", "The address"]] },
        after: { label: "Mullion", rows: [["A Markdown file", "The text, formatted, and as it was written"], ["A picture", "The picture and its size"], ["A web page", "Its title and description, and the page itself"]] },
      },
    ],
    notes: [
      "The first 384 KB of a text are read, and pictures up to 8 MB and 16 megapixels. A zip or a PDF has its name, type and size.",
      "Pictures inside a Markdown file from the web are not fetched.",
      "In the card, only a click on a link leaves the page, and it goes to your browser.",
      "An address that looks like it holds a key is not read, whatever the setting.",
      "The Page tab needs WebView2, which is part of Windows 11.",
    ],
  },

  "one-line-card": {
    problem:
      "Most of the time you point at a link to learn one thing: has this pull request merged, is this ticket mine. The card answered with a large box over the text you were reading, a row of buttons and a list of fields, and the state was somewhere in the middle of it. And whatever you wanted to do about it, such as moving a ticket on, still took a form or the browser.",
    how:
      "Pointing at a link now opens a card that is one line high: the service, the state, the title, the number, how long ago it changed, and <strong>For you</strong> when it waits for you. The arrow at its start opens the full card in the same place, with the description, the comments and all details in tabs, and folds it again. The next link of that kind opens the way you left the last one, also after a restart. Files and pictures start as the full card, and <code>Open links as</code> makes every link do that. A Jira ticket's status is a menu on the card: choose the new one and the badge changes. What it was stands beside it with <strong>Undo</strong>, as long as the workflow has a way back. Each kind of link can show rows of fields you choose, such as priority and type, under its line. <strong>Edit fields</strong> in the ⋯ menu sets them on the card itself, and the integration's page in Settings has the same editor. Drag the corner to resize a card: the size is kept for each kind, so tickets, chat messages, files and pictures each have their own, and a double-click goes back to the default. The pin keeps a card open. Drag it anywhere in the pane, and the next link opens a card of its own beside it. A plain web link shows the page's title, description and picture, read without cookies or sign-in.",
    steps: [
      "Set up GitHub or Jira under Settings → Integrations, print a link to a pull request or a ticket, and point at it. One line opens under the link.",
      "Press the arrow at its start. The line opens into the full card, and the arrow is still under the pointer to fold it again.",
      "On a Jira ticket, press the status and choose another one. <strong>Undo</strong> puts it back.",
      "Open the ⋯ menu and choose <code>Edit fields</code>. Add a row, press <code>Add a field</code>, type a few letters and pick one. After <code>Save</code> every ticket has that row.",
      "Press the pin, then point at another link. Both cards stay open; press the pin again to close the first.",
      "Point at the link of a pinned card. That card comes to the front with an edge in the accent color and moves a little, so you see which one it is.",
      "Without a mouse: <kbd>Ctrl+Shift+L</kbd> puts the keyboard on the card that is open. There <kbd>Space</kbd> opens and folds it, <kbd>Tab</kbd> goes from part to part and <kbd>Esc</kbd> leaves.",
    ],
    settings: [
      { key: "hyperlink.openAs", def: "\"oneLine\"", note: "oneLine or fullCard: what you see first when you point at a link, until you fold or unfold a card. Then each kind of link opens the way you left it. Changing this setting starts over. Files and pictures start as the full card either way." },
      { key: "hyperlink.webDetails", def: "\"always\"", note: "always, ask or never: whether a plain web page is asked for its title, description and picture. An address on your own network asks first, and one that looks like it holds a key is never read." },
      { key: "hyperlink.webDetailsSites", def: "[]", note: "Sites that load without asking while hyperlink.webDetails is ask, and hosts on your own network, as <code>network:nas.lan</code>. You add one from its card." },
      { key: "hyperlink.fieldRows", def: "{}", note: "The rows of fields on file cards. Those of a service are in <code>integrations.&lt;id&gt;.rows</code>." },
    ],
    media: [
      { kind: "compare", before: "one-line-card-issue-upstream", after: "one-line-card-issue", caption: "The same link under the pointer. Upstream repeats the address; Mullion says that the issue is open, what it is about and when it last changed." },
      { base: "one-line-card-full", caption: "A ticket after pressing the arrow: the state, the way to its parent, who wrote it, and tabs for the description, the comments and the details." },
      { base: "one-line-card-status", caption: "Right after choosing another status: the badge shows the new one, and Undo goes back to the old one." },
      { base: "one-line-card-fields", caption: "Choosing the fields for all Jira tickets, on the card itself." },
      { base: "one-line-card-rows", caption: "The line with the row that was just saved." },
      { base: "one-line-card-pinned", caption: "A pinned ticket stays while the next link opens its own card." },
      { base: "one-line-card-linked", caption: "In the next release: the pointer is on the link of the pinned card, and the card shows it." },
      { base: "one-line-card-nested", caption: "In the next release: a link in a card opens a card of its own, once <em>Cards for links inside a card</em> is on in Settings." },
      { base: "one-line-card-picture", caption: "The path of a picture: the picture itself, its size in pixels, and how large and how old the file is." },
    ],
    notes: [
      "When a service gives no answer, the card says why in words, for example that it needs a new token or that the ticket was not found, and the link still opens.",
      "A file on another computer is never opened, previewed or asked for because its path was printed. Its card says so and only copies the path. A file that Windows would run is shown in Explorer, never started.",
      "Sizes of cards, and whether you left them as one line, are kept in <code>state.json</code>, not in your settings.",
      "Two old settings no longer do anything, because the new card has one place for each: <code>hyperlink.tooltipHint</code> and <code>hyperlink.integrationDisplayMode</code>. They are still read, so an old settings file loads as before.",
      "Details of web pages need Windows 10 21H1 or newer.",
    ],
  },

  "tab-title-dots": {
    problem:
      "A tab title longer than its tab simply stopped where the tab did, often through the middle of a letter. <em>logs: tail</em> could be the whole title or the start of a longer one, and nothing told you which.",
    how:
      "The title sits in the tab after its icon and status marks. All of them were in a row that gives each part the width it asks for, so the title was laid out at its full length and the tab cut it off. The title now gets the width the marks leave, and ends in “…” when that is not enough. With the tabs at the left or right side there was a second cause: at every change of size, the tab control turned sideways scrolling back on, and the tabs were laid out wider than the strip. That stays off while the strip is vertical.",
    steps: [
      "Open enough tabs with long titles that they no longer fit. Each title ends in “…”.",
      "Set <code>Tab position</code> to Left and make the strip narrow. The same happens there, and the close buttons stay in view.",
      "Point at a tab to read its whole title.",
    ],
    media: [
      { kind: "compare", before: "tab-title-dots-upstream", after: "tab-title-dots", caption: "Four tabs with the same titles. Upstream stops in the middle of a word, or of a letter; Mullion ends each title in “…”." },
    ],
    upstream:
      "Open since January 2020 as #4240, marked as waiting for the tab control it comes from. The fix here is in the Terminal's own tab title, not in that control.",
  },

  "agents-page": {
    problem:
      "With several coding agents open, every tab has the icon of the shell it was started from. You can't tell Claude Code from Codex without opening the tab, and every busy tab has the same turning ring.",
    how:
      "Mullion knows an agent by its program, also in WSL, or by the name it gives when it reports a status. It only looks when something in the pane changes. The icon goes away when the agent ends.",
    steps: [
      "Start an agent, for example <code>claude</code> or <code>codex</code>. Its tab gets its icon.",
      "Open Settings → <em>Agents</em> to choose brand colors, one color, or no icons.",
      "Choose <em>Animated</em> or <em>Static</em> for the time it works, and which animation.",
    ],
    settings: [
      { key: "agentIcons", def: "\"color\"", note: "<code>color</code>, <code>monochrome</code> or <code>off</code>." },
      { key: "moreAgents", def: "[]", note: "Names of other programs that count as an agent, each with an icon if you like: <code>\"my-agent=🤖\"</code>." },
      { key: "workingIndicator", def: "\"animated\"", note: "<code>animated</code> or <code>static</code>." },
      { key: "workingAnimation", def: "\"ring\"", note: "<code>ring</code>, <code>dots</code>, <code>bars</code>, <code>pulse</code>, <code>orbit</code> or <code>braille</code>." },
    ],
    media: [
      { base: "agents-tabs", caption: "Five agents and what each is doing: working, waiting for an answer, 40% done, and finished." },
      { base: "agents-page", caption: "The Agents page." },
    ],
    notes: [
      "The <a href=\"docs/?t=agents\">documentation</a> shows how your own program can report what it is doing.",
      "An agent can say why it is idle: scheduled, listening for something, or waiting on other agents. Its tab then has a small clock, and the tooltip says until when.",
      "An agent inside tmux or another multiplexer is only seen when it reports a status itself.",
      "If you turned animations off, nothing moves.",
    ],
    upstream:
      "There is no request for it in Windows Terminal.",
  },

  "glyphs": {
    problem:
      "Icons in a terminal come from a font. A program that shows them asks you to install a patched font first, and where it's missing you see boxes. It can't have an icon that no font has.",
    how:
      "The program sends the outline once, as the path of an SVG file or as a glyph of a font, and prints it as a character from then on. Mullion draws it in the size of your text, with gradients and colors if it has any. An icon can spread over two cells.",
    steps: [
      "Paste this into PowerShell 7. It sends a check mark, and prints it in green:<br><code>\"`e_25a1;r;cp=100000;fmt=vg;vb=0,0,24,24;reply=0;stroke=2,fg:M20 6 9 17l-5-5`e\\`e[32m`u{100000}`e[0m done\"</code>",
      "Change the font size. The check mark stays sharp.",
    ],
    settings: [],
    media: [
      { base: "glyphs", caption: "Every icon here was sent by the program. No font has them." },
    ],
    notes: [
      "Only the 1,024 characters from U+100000 to U+1003FF can be drawn this way, so a program can't change letters or the icons of your font.",
      "Outlines can be sent as <code>vg</code> or <code>glyf</code>. <code>colrv0</code> and <code>colrv1</code> aren't supported, and a program can ask which are.",
      "A new outline for the same character also changes the text that is already on the screen.",
      "The <a href=\"https://github.com/raphamorim/rio/blob/main/specs/glyph-protocol.md\">specification</a> comes from the Rio terminal.",
    ],
    upstream:
      "Asked for in #20920, and declined.",
  },

  "tmux": {
    problem:
      "tmux keeps programs running on a server, but it draws its windows and panes itself, inside one tab. The mouse, scrolling, search and selecting work its way or not at all, and every shortcut starts with a prefix.",
    how:
      "tmux has a mode in which it leaves the drawing to the terminal. Mullion opens a tab for each window and a pane for each pane, and tells tmux what you do to them. They change when tmux says so, so another client of the session, or a script, can change them too.",
    steps: [
      "Open a profile in Settings, go to <em>Terminal Emulation</em> and turn on <em>Show tmux windows as tabs</em>.",
      "Run <code>tmux -CC</code> in it, or <code>ssh server -t tmux -CC new -A -s work</code>.",
      "Open tabs and split panes with the shortcuts you know. They are windows and panes of tmux.",
      "Press <kbd>Q</kbd> in the first tab to detach. <code>tmux -CC attach</code> brings everything back.",
    ],
    settings: [
      { key: "tmuxControl", def: "false", note: "Per profile. A program in the terminal can open tabs this way." },
    ],
    media: [
      { base: "tmux", caption: "A tmux session with three windows. The selected one has three panes." },
    ],
    notes: [
      "Closing a tab or a pane ends what runs in it. Closing the window doesn't.",
      "The tabs of tmux can't be dragged to another window.",
      "The <a href=\"docs/?t=tmux\">documentation</a> says what each action does in tmux.",
    ],
    upstream:
      "Asked for in #3656. The part that talks to tmux started as #18928, which is still open there.",
  },

  "keep-running": {
    problem:
      "A program ends with its window. Close the wrong one, or update the terminal, and an hour of work is gone. Session restore brings back the text and can start the program again, but it can't bring back the one that was running.",
    how:
      "When the window closes, a small program takes over the connection to your programs and reads what they print. When the window is restored, it gives them back: first the history, then the screen exactly as it was, then everything since. The programs notice nothing.",
    steps: [
      "Open a profile in Settings, go to <em>Advanced</em> and turn on <em>Keep running when the window is closed</em>.",
      "Open a tab with it, start something that takes a while, and close the window.",
      "Reopen the window from <em>Recently closed windows</em>, or start Mullion again.",
      "<em>Settings → Session restore → Running without a window</em> lists what is running, with a button to open each and one to end it.",
    ],
    settings: [
      { key: "keepRunning", def: "false", note: "Per profile. Applies to new tabs." },
    ],
    media: [
      { base: "keep-running", caption: "Programs that are running without a window." },
    ],
    notes: [
      "Closing a tab still ends its program.",
      "Signing out of Windows ends everything. After that, session restore can start agents and multiplexers again.",
      "The last 32 MB of what a program prints without a window are kept.",
      "It doesn't work in windows opened as administrator.",
    ],
    upstream:
      "Declined for Windows Terminal in #20077.",
  },

  "shaders": {
    problem:
      "Windows Terminal runs one shader per pane, written in HLSL. Most terminal shaders are written in GLSL for Ghostty or Shadertoy, and one that follows the cursor couldn't be made at all.",
    how:
      "GLSL files are translated when they are loaded. Each shader gets the picture the one before it has drawn. A RetroArch preset, a <code>.slangp</code> file, is several shaders in a row with their pictures and settings, and counts as one. If a file has a mistake, Mullion shows what is wrong and in which line, and leaves it out.",
    steps: [
      "Open a profile in Settings, go to <em>Appearance → Shaders</em> and select <em>Add a shader</em>.",
      "Pick a <code>.glsl</code>, <code>.hlsl</code> or <code>.slangp</code> file, and put several in order with the arrows.",
      "Run <em>Toggle terminal visual effects</em> to turn all of them off and on.",
    ],
    settings: [
      { key: "shaders", def: "[]", note: "The files, in order. They run after <code>experimental.pixelShaderPath</code>." },
      { key: "shaderAnimation", def: "\"focused\"", note: "<code>focused</code>, <code>always</code> or <code>never</code>." },
    ],
    media: [
      { base: "shaders", caption: "A cursor trail, from the samples that come with Mullion." },
      { base: "shaders-retroarch", caption: "A preset from RetroArch that imitates a tube television." },
    ],
    notes: [
      "A shader that moves keeps the graphics card busy.",
      "The <a href=\"docs/?t=shaders\">documentation</a> shows how to write one.",
    ],
    upstream:
      "Several shaders are asked for in #13568, and the cursor in #20704. Both are open.",
  },

  "gradients": {
    problem:
      "A background is one color, or a picture you have to find and save first.",
    how:
      "Up to 12 soft spots of color are drawn behind the text by the graphics card. The background color of your color scheme shows between them, and a background image goes on top.",
    steps: [
      "Open a profile in Settings and go to <em>Appearance → Background gradient</em>.",
      "Under <em>Start from</em>, choose one that comes close.",
      "Move the sliders and choose a motion. The preview follows.",
    ],
    settings: [
      { key: "backgroundGradient", def: "[]", note: "One line per color, such as <code>\"#7a3cff66 15% 20% 60%\"</code>: color, from the left, from the top, size." },
      { key: "backgroundGradientMotion", def: "\"none\"", note: "<code>none</code>, <code>drift</code>, <code>breathe</code> or <code>orbit</code>." },
    ],
    media: [
      { base: "gradients", caption: "One of the gradients to start from." },
    ],
    notes: [
      "In a high contrast theme there is no gradient.",
      "With animation effects off in Windows, it stands still.",
    ],
    upstream:
      "Asked for in #4679. Microsoft decided not to do it.",
  },

  "streamer-mode": {
    problem:
      "One <code>cat .env</code> while you share your screen, and a password is on everybody's screen and in the recording.",
    how:
      "Mullion looks for tokens that start in a known way and for values with a telling name, such as <code>password</code>, and draws dots over them. The text itself doesn't change.",
    steps: [
      "Turn on Settings → Interaction → <em>Streamer mode</em>, or run <em>Turn streamer mode on or off</em>.",
      "Work as usual. <em>Streamer mode</em> shows in the tab row.",
      "Click that to turn it off again.",
    ],
    settings: [
      { key: "streamerMode", def: "false", note: "For every window, also after a restart." },
      { key: "streamerModeHide", def: "[]", note: "Regular expressions for what else to hide." },
      { key: "streamerModeShowKeys", def: "false", note: "Writes the keys you press at the bottom of the pane." },
    ],
    media: [
      { base: "streamer-mode", caption: "A file with settings. The names stay readable, the secrets don't." },
    ],
    notes: [
      "It can't catch everything. A secret without a usual form or a telling name looks like any other word.",
      "Tab titles, pictures and notifications aren't covered.",
    ],
    upstream:
      "Asked for in #16421, which is still open.",
  },

  "read-aloud": {
    problem:
      "You start a long command and look at something else. To know what it said, you have to come back and read.",
    how:
      "With shell integration on, Mullion knows where the output of a command begins. Frames, rules and icons are left out, and lines that belong together are read as one sentence.",
    steps: [
      "Select text, or nothing for the whole output of the last command.",
      "Right-click and choose <em>Read aloud</em>, or run <em>Read aloud, or stop reading</em>.",
      "Click <em>Stop reading</em> in the corner of the pane when you've heard enough.",
    ],
    settings: [
      { key: "readAloudVoice", def: "\"\"", note: "The name of a voice. Empty for the one chosen in Windows." },
      { key: "readAloudSpeed", def: "1", note: "From 0.5 to 6." },
    ],
    media: [
      { base: "read-aloud", caption: "The button that stops it, while the output is read." },
    ],
    notes: [
      "It has no key until you give it one.",
      "You don't need this with a screen reader. Those work with Mullion as they are.",
    ],
    upstream:
      "There is no request for it in Windows Terminal.",
  },

  "font-styles": {
    problem:
      "One font draws everything. If its italics are hard to read or it has no icons, you have to choose another font for all of your text.",
    how:
      "Each kind of text falls back to the usual font for what you leave empty. The size of a cell never changes, so columns stay in line.",
    steps: [
      "Open a profile in Settings and go to <em>Appearance → Bold and italic fonts</em>.",
      "For symbols, write a line such as <code>U+E000-U+F8FF=Symbols Nerd Font Mono</code> under <em>Fonts for certain characters</em>.",
    ],
    settings: [
      { key: "font.boldFace", def: "none", note: "Also <code>italicFace</code> and <code>boldItalicFace</code>." },
      { key: "font.boldWeight", def: "0", note: "0 is the usual weight, 700 for bold. Also <code>italicWeight</code> and <code>boldItalicWeight</code>." },
      { key: "font.ranges", def: "[]", note: "One line per font, the first match counts." },
    ],
    media: [
      { base: "font-styles", caption: "Italic text in a font of its own, and symbols from another one." },
    ],
    notes: [
      "To turn slanted text off, choose an italic font that has no italics.",
    ],
    upstream:
      "Part of #1790, the collection of wishes about fonts, which is still open.",
  },

  "pane-starting": {
    problem:
      "A shell in WSL or with a big profile can take seconds to start. Until then the pane is empty, and it looks as if nothing happens.",
    how:
      "Shell integration tells Mullion when the prompt is there. Without it, the light goes when the first output has come to a rest, and after eight seconds at the latest.",
    steps: [
      "Turn on Settings → Appearance → <em>Show that a new pane is starting</em>.",
      "Open a tab with a shell that takes a moment.",
    ],
    settings: [
      { key: "showPaneStarting", def: "false", note: "Off by default." },
    ],
    media: [
      { base: "pane-starting", caption: "A light in Windows' accent color runs along the edge of the pane." },
    ],
    notes: [
      "With animations off, the edge is lit without moving.",
      "You won't see it with a shell that starts in an instant.",
    ],
    upstream:
      "#3991 asks for a ring on the tab instead. It is still open.",
  },

  "vi-keys": {
    problem:
      "Mark mode moves with the arrow keys and selects with Shift. To copy a path from forty lines up you press Up forty times, or reach for the mouse.",
    how:
      "In mark mode a cursor of its own moves over the text and the history, with the motions of vi. What it selects is an ordinary selection, so copying works as always. A letter without a meaning does nothing, and never reaches the shell.",
    steps: [
      "Turn on Settings → Interaction → <em>Vi keys in mark mode</em>.",
      "Press <kbd>Ctrl+Shift+M</kbd> in a pane. <em>VI</em> shows in its corner.",
      "Move with <kbd>k</kbd>, <kbd>w</kbd> or <kbd>[[</kbd>, select with <kbd>v</kbd>, and copy with <kbd>y</kbd>. <kbd>Esc</kbd> brings you back.",
    ],
    settings: [
      { key: "viMode", def: "false", note: "Mark mode works as in Windows Terminal while this is off." },
      { key: "viModeKeys", def: "[]", note: "Your own keys, such as <code>\"H lineStart\"</code>. They win over the ones that are there." },
    ],
    media: [
      { base: "vi-keys", caption: "Four lines selected with <kbd>V</kbd> and <kbd>3k</kbd>. The badge says what is being selected." },
    ],
    notes: [
      "The <a href=\"docs/?t=vi-keys\">documentation</a> lists all the keys and the names of the actions.",
      "Marks, macros and registers are not there.",
    ],
    upstream:
      "Asked for in #11868, which is still open.",
  },

  "iterm-images": {
    problem:
      "There are three common ways to send a picture to a terminal. Windows Terminal understands Sixel, and a tool that only knows iTerm2's way showed nothing.",
    how:
      "The picture takes the same path as a kitty one, so it scrolls with the text and you can enlarge, copy and save it. Photos are turned the right way up.",
    steps: [
      "Run a program that sends images this way, for example iTerm2's own <code>imgcat</code> script in WSL.",
      "If a program lets you pick the format, pick <em>iTerm2</em>.",
    ],
    media: [
      { base: "iterm-images", caption: "A PNG, a JPEG and a GIF, sent by a small script." },
    ],
    notes: [
      "Of an animated GIF you see the first picture.",
      "An image that is wider than the space it has is made smaller.",
    ],
    upstream:
      "There is no request for it in Windows Terminal.",
  },

  "shell-integration": {
    problem:
      "A terminal sees one stream of text. It can't tell your command from its output, so it can't jump between commands, select an output, or say that one failed. A shell can tell it, but only after you paste a script into its startup file, and each shell needs a different one.",
    how:
      "When a profile starts a known shell and nothing else, Mullion adds a small script to it. The script marks each prompt, command and output, and reports the exit code and the folder. It runs after your own startup files, and does nothing if they already set such marks.",
    steps: [
      "Open a tab with PowerShell, cmd, Git Bash or a WSL distribution. There is nothing to set up.",
      "Press the keys you gave <code>scrollToMark</code> to jump from one command to the next.",
      "Duplicate the tab: the new one is in the same folder.",
    ],
    settings: [
      { key: "shellIntegration", def: "true", note: "Per profile. Turn it off to start the shell exactly as its command line says." },
    ],
    media: [
      { base: "shell-integration", caption: "Three commands in PowerShell. The scroll bar has a mark for each, and the one that failed is red." },
    ],
    notes: [
      "cmd can say where its prompts are and which folder it is in, but not whether a command failed.",
      "A command line with a command or script of its own is never changed.",
      "The shell at the other end of an SSH connection is not set up.",
    ],
    upstream:
      "Windows Terminal understands the same marks, and its documentation has a script to paste into the startup file of each shell.",
  },

  "text-alerts": {
    problem:
      "You start something slow, go to another tab, and keep coming back to see whether it said <em>failed</em> yet.",
    how:
      "Mullion looks at each line as it is finished. When the text comes up in a pane you are not looking at, its tab shows an eye with a count. In the pane you are in, nothing happens.",
    steps: [
      "Select some text, right-click it and pick the entry that watches for it. That lasts as long as the pane.",
      "For every tab of a profile, open Settings → the profile → Advanced → <em>Watch for text</em> and write one regular expression per line.",
      "Go to another tab. When the text comes up, the tab counts it. Click the notification to go to the line.",
    ],
    settings: [
      { key: "watchFor", def: "[]", note: "Regular expressions to watch for, per profile." },
      { key: "watchForAction", def: "all", note: "How to tell you: <code>tab</code>, <code>taskbar</code> and <code>notification</code>, or several of them." },
    ],
    media: [
      { base: "text-alerts", caption: "The build log is in another tab. Its tab shows that the text came up three times." },
    ],
    notes: [
      "The actions are <code>watchText</code> and <code>stopWatchingText</code>, so you can give them keys.",
      "The settings page says so when an expression isn't valid.",
    ],
    upstream:
      "Asked for in #5916 since 2020, which is still open. A design for it (#15700) was closed.",
  },

  "pop-out-pane": {
    problem:
      "You want to keep an eye on a build or a log while you work in the browser, and a whole terminal window is too much for that.",
    how:
      "The pane moves to a small window without a tab row, and its program doesn't notice. The place it came from is remembered, so it goes back there.",
    steps: [
      "Right-click in a pane, or open its tab's menu, and pop it out.",
      "Drag the small window where you want it. Mullion remembers the spot.",
      "Close the small window to put the pane back.",
    ],
    media: [
      { base: "pop-out-pane", caption: "A build log in a small window, in front of the window it came from." },
    ],
    notes: [
      "The action is <code>popOutPane</code>, so you can give it a key.",
    ],
    upstream:
      "Windows Terminal can keep a whole window on top, but not a single pane.",
  },

  "mullion-links": {
    problem:
      "A setup guide says: open a terminal, go to this folder, run this. A link can do the first two for you and prepare the third.",
    how:
      "Windows hands the link to Mullion, which reads it strictly: a part it doesn't know, a hidden character or a folder on another computer, and nothing opens. A link that runs a command shows the whole command first, and starts nothing until you say so.",
    steps: [
      "Turn on Settings → Interaction → <em>Open mullion:// links</em>.",
      "Write a link such as <code>mullion://open?folder=C:/work/site</code>.",
      "Click it, or run it with <code>start</code>.",
    ],
    settings: [
      { key: "mullionLinks", def: "false", note: "While it is off, Mullion only says so when you click a link." },
    ],
    media: [
      { base: "mullion-links", caption: "A link that runs a command. Nothing runs until you agree." },
    ],
    notes: [
      "There are four kinds: <code>open</code>, <code>run</code>, <code>workspace</code> and <code>session</code>. The <a href=\"docs/?t=links\">documentation</a> has them all.",
    ],
    upstream:
      "Asked for in #4842 since 2020, which is still open. Windows Terminal has no links of its own.",
  },

  "dim-panes": {
    problem:
      "With four panes in a tab, a thin line around one of them is all that says where your typing goes.",
    how:
      "A layer over each pane you are not in fades its text and images. It takes the background color of that pane, so a light pane doesn't turn grey.",
    steps: [
      "Open Settings → Appearance → <em>Dim inactive panes</em>.",
      "Pick how strong it should be. Around 40 is a good start.",
      "Pick a color, if you want every pane to fade into the same one.",
    ],
    settings: [
      { key: "inactivePaneDim", def: "0", note: "In percent, up to 80. 0 turns it off." },
      { key: "inactivePaneDimColor", def: "\"\"", note: "Empty means the background of each pane." },
    ],
    media: [
      { base: "dim-panes", caption: "Three panes. The one at the bottom left is the one you type in." },
    ],
    notes: [
      "A pane that receives what you type in another one isn't dimmed.",
      "Nothing is dimmed while Windows uses a contrast theme.",
    ],
    upstream:
      "Windows Terminal can give an unfocused pane other colors, one profile at a time, but can't dim it.",
  },

  "tab-groups": {
    problem:
      "Twenty tabs in one row are twenty titles to read. Which of them belong to the same project is something only you know, and you have to work it out again every time you look.",
    how:
      "The first tab of a group carries its name, and the others a bar in its color. The tabs of a group always sit next to each other: dropping a tab between two of them adds it, and dragging it away takes it out. A collapsed group is only its name and the number of tabs in it, plus the tab you are in. When a hidden tab rings the bell or its program is waiting for you, the name shows a question mark.",
    steps: [
      "Right-click a tab, open <code>Tab group</code> and pick <code>New group...</code> Give it a name and a color.",
      "Right-click another tab and pick the group from the same menu, or drag the tab between two tabs of the group.",
      "Click the name to collapse the group, and again to expand it.",
      "Pick <code>Name and color...</code> in the menu to move, ungroup or close the whole group, or to open a new tab in it.",
    ],
    settings: [
      { key: "newTabGroup", def: "\"none\"", note: "<code>currentTab</code> puts a new tab in the group of the tab you were in. <code>folder</code> makes a group for each folder that two or more tabs start in." },
    ],
    media: [
      { base: "tab-groups", caption: "Two groups in one row: the first is open, the second is collapsed to its name and the number of its tabs." },
      { base: "tab-groups-panel", caption: "The panel of a group, with everything you can do with it." },
    ],
    notes: [
      "The actions are <code>groupTab</code>, <code>ungroupTab</code>, <code>toggleTabGroup</code>, <code>focusTabGroup</code>, <code>moveTabGroup</code> and <code>closeTabGroup</code>, so you can give them keys.",
      "A pinned tab is never in a group.",
      "Two groups with the same name become one.",
    ],
    upstream:
      "Asked for in #8267, which is still open. Windows Terminal has no tab groups.",
  },

  "pinned-tabs": {
    problem:
      "Some tabs stay open all day, such as a log or a server. They drift through the row as others come and go, and one <em>Close other tabs</em> takes them along.",
    how:
      "Pinned tabs sit in front of all others, and new or dragged tabs always end up behind them. Each is as small as its icon. A program that is waiting for you, or a bell, still shows beside the icon, and the tab grows to make room for it.",
    steps: [
      "Right-click a tab and pick <code>Pin tab</code>.",
      "Drag pinned tabs to change their order among themselves.",
      "Pick <code>Unpin tab</code> to put it back with the others.",
    ],
    settings: [
      { key: "pinnedTabsShowIconOnly", def: "true", note: "Turn it off to keep the titles. With the tabs on the left or right, pinned tabs always have one." },
    ],
    media: [
      { base: "pinned-tabs", caption: "A pinned tab in front of three others." },
    ],
    notes: [
      "A pinned tab has no close button. <em>Close other tabs</em>, <em>Close tabs after this</em> and a middle click leave it alone; <em>Close tab</em> in its menu still closes it.",
      "It stays pinned when the window is restored and when you move it to another window.",
      "The action is <code>toggleTabPinned</code>, so you can give it a key.",
    ],
    upstream:
      "Asked for in #5969 since 2020, which is still open. A pull request for it (#20776) was closed without being merged.",
  },

  "key-sequences": {
    problem:
      "Every shortcut takes a key press away from the programs in the terminal, and the good ones are gone quickly. Editors solved this long ago with shortcuts of two keys, one after the other.",
    how:
      "A shortcut can be any number of key presses in a row, written with spaces between them. After the first one the corner of the window shows what you pressed and waits for the next. If what follows is not a shortcut, it says so and nothing happens.",
    steps: [
      "Open Settings → Shortcuts and add a shortcut to an action.",
      "Press the first keys, then the <code>+</code> beside the box, then the next key.",
      "Or write it in <code>settings.json</code>: <code>{ \"keys\": \"ctrl+k s\", \"id\": \"Terminal.DuplicatePaneAuto\" }</code>",
    ],
    settings: [
      { key: "keySequenceTimeout", def: "3000", note: "How long Mullion waits for the next key, in milliseconds." },
    ],
    media: [
      { base: "key-sequences", caption: "After Ctrl+K, the corner of the window says which keys were pressed and that it is waiting for the next one." },
    ],
    notes: [
      "A shortcut that begins with the keys of another one can't be reached, because the shorter one always wins. The settings page says so and offers to remove the one in the way.",
      "Global shortcuts, such as the one that summons a window, can only be a single key press.",
    ],
    upstream:
      "Asked for in #1334 since 2019, which is still open. Windows Terminal takes single key presses only.",
  },

  "tab-picture": {
    problem:
      "To see whether the build in another tab is done, you have to go there and come back.",
    how:
      "The picture is not a screenshot: it shows the same surface the pane itself draws on, in small, so it moves as the pane does. All panes of the tab are in it, where they are in the tab.",
    steps: [
      "Rest the pointer on a tab you are not in.",
      "Click the picture to switch to that tab, or move away and it closes.",
    ],
    settings: [
      { key: "tabPicture", def: "true", note: "Turn it off for the plain tooltip." },
      { key: "tabPictureDelay", def: "400", note: "How long the pointer has to rest on the tab, in milliseconds." },
      { key: "tabPictureWidth", def: "500", note: "How wide the picture is, in pixels." },
    ],
    media: [
      { base: "tab-picture", caption: "The pointer on a tab with two panes: a build that is running, and notes beside it." },
    ],
    notes: [
      "It works with the tabs on any side of the window.",
      "On a tab with an agent session, the picture is part of the <a href=\"feature.html?id=tab-session-card\">session card</a>.",
    ],
    upstream:
      "Asked for in #7093 since 2020, which is still open. Windows Terminal shows a tooltip with the tab's title.",
  },

  "reopen-windows": {
    problem:
      "Windows Terminal saves the tabs of the last window to close, and only that one. With a full window and a forgotten empty one open, closing the full one first loses every tab in it: the next launch restores the empty one. A tab or a pane closed by mistake can be brought back, but a window cannot.",
    how:
      "When a window closes while others stay open, Mullion saves it before it goes: its tabs and panes, where it was, what was on screen, and the commands that resume the programs in it. The last ten are kept, newest first, also after a restart. The window button at the start of the tab row lists them under <strong>Recently closed windows</strong>, and <code>restoreLastClosed</code> opens the newest one once there is no closed tab or pane left to bring back in the window you are in. Windows closed less than half a minute apart, ending with the last one, count as one session, and the next launch opens them all.",
    steps: [
      "Open two windows and put a few tabs in one of them.",
      "Close the one with the tabs.",
      "In the other, choose the window button at the start of the tab row, then <strong>Recently closed windows</strong>, then the window. It opens where it was, with its tabs.",
      "Set <code>When Terminal starts</code> to <strong>Restore window layout and content</strong>, close both windows one after the other, and start Mullion again: both come back.",
    ],
    settings: [
      { key: "firstWindowPreference", def: "defaultProfile", note: "Set it to persistedLayout or persistedLayoutAndContent to restore windows at launch. Recently closed windows is there either way." },
    ],
    media: [
      {
        kind: "evidence",
        caption: "A window with three tabs is closed, then a window with one, and the Terminal starts again. Upstream opens only the second; Mullion opens both.",
        source: "persistedWindowLayouts in state.json after the last window closed",
        columns: ["Window", "Tabs"],
        before: { label: "Windows Terminal Canary 1.27.3571.0 (upstream)", rows: [["Closed first: Build, Server, Tests", "not saved"], ["Closed last: Spare", "1"]], mark: [0] },
        after: { label: "Mullion (Test slot)", rows: [["Closed first: Build, Server, Tests", "3"], ["Closed last: Spare", "1"]], mark: [0] },
        note: "The same tabs were opened in both, with <code>firstWindowPreference</code> set to restore the layout.",
      },
    ],
    notes: [
      "A window with a name comes back with all its split panes. They used to be lost.",
      "A window whose last tab closed on its own is not in the list. Neither is one you gave a name: it is in the same menu, under its name.",
      "What was on screen comes back only with <code>persistedLayoutAndContent</code>.",
      "A program on the control pipe cannot use <code>restoreLastClosed</code> to open a window.",
    ],
  },

  "restored-tab-command": {
    problem:
      "Open a tab with <code>wt --title Build cmd /k build.cmd</code>, let the settings reload once, and close the window. The next launch opens a bare Command Prompt: the command and the title are gone. Editing settings.json reloads the settings, and so does Windows switching between light and dark, so most sessions that last a day are affected.",
    how:
      "A settings reload gives every pane the plain settings of its profile, and the layout was saved by reading them back. Each pane now remembers what it was opened with wherever that differs from its profile: command, folder, title and tab color. What the profile does say is left out, so a pane still follows an edit of its profile.",
    steps: [
      "Set <code>When Terminal starts</code> to restore the window layout.",
      "Run <code>mullion --title Build --suppressApplicationTitle cmd /k echo building</code>.",
      "Change any setting and save, then close the window and start Mullion again. The tab is called Build and runs its command.",
    ],
    media: [
      {
        kind: "evidence",
        caption: "The same two tabs, saved after a settings reload. Upstream saves the profile's title and command; Mullion saves the ones the tabs were opened with.",
        source: "persistedWindowLayouts in state.json after a settings reload and closing the window",
        columns: ["Tab title", "Command"],
        before: { label: "Windows Terminal Canary 1.27.3571.0 (upstream)", rows: [["Command Prompt", "%SystemRoot%\\System32\\cmd.exe"], ["Command Prompt", "%SystemRoot%\\System32\\cmd.exe"]], mark: [0, 1] },
        after: { label: "Mullion (Test slot)", rows: [["Build", "cmd /k echo building"], ["Server", "cmd /k echo serving"]], mark: [0, 1] },
      },
    ],
    upstream: "Not reported upstream as far as we could find.",
  },

  "dock-fit": {
    problem:
      "Windows 11 rounds the corners of every top-level window. A quake window, or one docked to a screen edge, sits flush against that edge, so the rounding leaves a wedge of desktop showing at each corner. And a docked window was sized against the work area once, when it docked: when the taskbar changed size or another app bar (Copilot, in the upstream report) took a strip of the screen, the window kept covering it, or left a gap.",
    how:
      "While a window is in quake mode or docked, it asks the Desktop Window Manager for square corners (<code>DWMWA_WINDOW_CORNER_PREFERENCE</code>), and hands them back to the system default when it stops being docked. A quake window is named before its window exists, so the corners are applied again once it does. Windows 10 does not know the attribute and has nothing to undo. For the work area, the window listens for <code>WM_SETTINGCHANGE</code> with <code>SPI_SETWORKAREA</code>, which the taskbar and every app bar broadcast, and re-fits from a message it posts to itself rather than inside the broadcast. It is never shown, raised or activated by this. A minimized window is marked and re-fitted when it is next restored. A fullscreen or maximized window is left alone. The dock keeps the thickness you dragged it to and takes only its edge and its length from the new work area, and a broadcast that leaves this monitor's work area unchanged does nothing.",
    steps: [
      "Summon a quake window (<code>wt -w _quake</code>, or the Quake mode action), or set <code>Dock the window</code> under Personalization.",
      "Look at its corners on Windows 11: square, flush with the screen edge.",
      "Change the taskbar's size, or turn on an app bar that reserves screen space. The docked window re-fits to the new edge.",
      "Undock it, or leave quake mode, and the corners round again.",
    ],
    settings: [
      { key: "dockWindow", def: "\"off\"", note: "Any value but off docks the window, and with it gets the square corners and the work-area re-fit. Quake mode always has both." },
    ],
    media: [
      { kind: "compare", aligned: true, frame: "square", before: "dock-fit-corners-before", after: "dock-fit-corners-after", caption: "The top corners of a quake window on Windows 11: rounded in upstream, square in Mullion." },
      { kind: "compare", pending: true, aligned: true, before: "dock-fit-workarea-before", after: "dock-fit-workarea-after", caption: "A docked window after the taskbar grows: upstream keeps its old size and runs under the taskbar; Mullion re-fits." },
    ],
    notes: [
      "The re-fit never makes a dismissed quake window reappear. Dismissing minimizes and hides it, so it is only marked, and fitted when you summon it.",
    ],
    upstream:
      "Both are open upstream. #10534 (2021): a maintainer said quake windows should not be rounded, and nothing landed. #16067 (2023): the maintainer named the fix, listening for <code>SPI_SETWORKAREA</code>, and it was never written.",
  },

  "early-upstream-fixes": {
    problem:
      "Some upstream bugs have a fix that is written, tested and reviewed, and then waits in the queue for months. Others are small, labelled Help Wanted, and have sat open for years with nobody on them. Running a fork means neither has to wait.",
    how:
      "A fix from upstream is cherry-picked with <code>git cherry-pick -x</code>, which keeps the original author and records the upstream commit each one came from, including any changes a maintainer asked for in review; when upstream merges it, the next merge brings in the same change and git reconciles the two. A fix written here is kept small and names the issue in its commit and in the code, so the next upstream merge conflicts as little as possible.",
    notes: [
      "Only changes whose review has settled are taken from upstream, with one exception: the kitty graphics pull request, whose review is still open. Any other pull request still being argued over is left to finish.",
      "A fix written here goes no further: Mullion opens nothing against microsoft/terminal.",
    ],
  },

  "keep-unsent-text": {
    problem:
      "Mullion can reopen an agent's conversation after a restart, but not the message you were still writing. Agents save a message once you send it, not before. Close the window, sign out, or lose power, and a half-written page of instructions is gone.",
    how:
      "Every two seconds Mullion reads the agent's prompt off the screen and saves the text in a file next to your settings. When the pane is restored and the agent has its conversation open again, Mullion pastes the text into the prompt, without Enter. Each agent draws its prompt differently, so Mullion knows the frame, the marks and the wrapping of each one. An agent it doesn't know is left alone. Long pastes, which agents show only as a short stand-in, come back in full if you pasted them in this pane.",
    steps: [
      "Under Settings → Session Restore, set <code>When Terminal starts</code> to restore the layout.",
      "Open <code>Resume programs</code> and turn on <code>Keep text you have not sent</code>.",
      "Start Claude Code or another agent from the list below, send it one message, then type another and don't send it.",
      "Close Mullion and open it again. The conversation is back, with your text in the prompt.",
    ],
    settings: [
      { key: "keepUnsentText", def: "false", note: "Keep text typed into an agent and not sent. Turning it off deletes the saved text." },
    ],
    media: [
      { kind: "compare", before: "keep-unsent-text-off", after: "keep-unsent-text", caption: "Claude Code after Mullion was killed and started again. With the setting off, the prompt is empty; with it on, the two lines that were never sent are back." },
      { base: "keep-unsent-text-settings", caption: "The setting, under Session Restore, Resume programs." },
    ],
    notes: [
      "Works for Claude Code, Cline, Codex, Copilot, Gemini, Kilo, Kimi, Mastra Code, omp, OpenCode, pi and Qwen Code.",
      "After a crash, the last two seconds of typing can be missing.",
      "Text too long for the prompt to show at once comes back as the last version that did fit.",
      "Pictures attached to a prompt are not kept.",
      "An agent opened without sending anything has no conversation to go back to, so its text is not put back either.",
      "Until you send it, the text is in a plain file that any program running as you can read. It is deleted when you send or clear the text, and when you turn the setting off.",
      "An agent that changes how its prompt looks needs an update of Mullion before its text is kept again.",
    ],
    upstream:
      "Upstream restores windows and text output, not running programs, so there is no agent to give the text back to.",
  },

  "cell-size": {
    problem:
      "To draw a picture, a program works out how many rows and columns it needs, and for that it asks the terminal how large a cell is. Upstream always answers 10 by 20 pixels, whatever the font, its size, the line height and the display scaling. With any other shape of cell the picture gets a box that does not match it, and is shown with empty bands beside or above it.",
    how:
      "Mullion answers with the size of a cell on your screen. The question is answered by ConPTY, the part of Windows between the program and the terminal, which knows nothing about fonts. A new signal tells it the size when a session starts, and again when the font, the line height or the display scaling changes. It covers the three ways programs ask: <code>CSI 16 t</code>, <code>CSI 14 t</code> and iTerm2's <code>ReportCellSize</code>. Sixel, kitty and iTerm2 pictures are laid out with the same size.",
    steps: [
      "In a pane, run <code>printf '\\e[16t'; read -rs -t 1 -d t a; echo \"${a#*[}\"</code> in bash. It prints 6, then the height and the width of a cell in pixels.",
      "Set the line height of the profile to 2 (Settings, the profile, Appearance) and run it again: the height has changed.",
      "Show a picture with a program that draws them. It fills its box.",
    ],
    media: [
      {
        kind: "evidence",
        caption: "What a program is told when it asks for the size of a cell, width by height in pixels. Upstream's answer never changes; Mullion's is the size on the screen.",
        source: "CSI 16 t, asked in a pane at 150% display scaling",
        columns: ["Font and line height", "Answer"],
        before: { label: "Windows Terminal (upstream's main branch, 23 December 2026)", rows: [["10 pt", "10 × 20"], ["10 pt, line height 2", "10 × 20"], ["16 pt", "10 × 20"]], mark: [1, 2] },
        after: { label: "Mullion (Test slot)", rows: [["10 pt", "12 × 26"], ["10 pt, line height 2", "12 × 40"], ["16 pt", "19 × 38"]], mark: [1, 2] },
        note: "Mullion's answers were read in a pane. Upstream's is a fixed value in its code: <code>SixelParser::CellSizeForLevel</code>.",
      },
    ],
    notes: [
      "A program that asked before you changed the font keeps drawing with the old size until it asks again.",
      "A picture already on the screen is not laid out again.",
      "Every session has <code>COLORTERM=truecolor</code>, also in WSL, unless it is set already. Programs that look for it use all colors instead of 256.",
      "<code>MULLION_SESSION</code> holds the same id as <code>WT_SESSION</code>, which stays set.",
      "On Linux, a program that asks the kernel instead (<code>TIOCGWINSZ</code>) still gets no pixel size: WSL does not pass it on.",
    ],
    upstream:
      "Reported in #8581 (2020), still open. COLORTERM is #11057 (2021), also open; a pull request for it, #20420, was closed without being merged.",
  },

  "kitty-graphics": {
    problem:
      "Upstream's Terminal can draw Sixel images and nothing else. Many newer programs send pictures with the kitty graphics protocol instead: full color, transparency, and images that move with the text around them. In the Terminal those pictures were dropped, or showed as a block of stray characters where the image should be. Claude Code draws its image thumbnails this way.",
    how:
      "The code is upstream's open pull request #20872, ported onto this fork. The terminal decodes each upload (PNG, or raw RGB and RGBA, optionally zlib-compressed), keeps it in a store of up to 320 MB per screen buffer, and the renderer draws it over or under the text. A program can place an image at the cursor, crop it, or print Unicode placeholder characters that the image is drawn into, which is what full-screen programs use because the picture then scrolls and clears like text. Three upstream parser fixes come with it, including #20953, which lets a terminal's reply to an image query reach the program that asked. One fix is Mullion's own: ConPTY could ask the terminal for the cursor position in the middle of an upload, which cut the image off and spilled the rest as text (#19621). It now waits until the sequence is finished.",
    steps: [
      "In a pane, run a program that supports the kitty graphics protocol. The picture appears in the pane.",
      "Claude Code turns images on by itself only in terminals it knows by name. For Mullion, add this to the profile it runs in, in settings.json, and open a new tab: <code>\"environment\": { \"CLAUDE_CODE_FORCE_TERMINAL_IMAGES\": \"1\", \"CLAUDE_CODE_IMAGE_THUMBNAILS\": \"1\" }</code>.",
      "Ask Claude Code to read a PNG. A thumbnail of it appears under the tool call.",
    ],
    media: [
      { kind: "compare", before: "kitty-graphics-upstream", after: "kitty-graphics", aligned: true, caption: "The same program sending two pictures, the left one placed at the cursor and the right one through placeholder characters. Upstream shows an empty space and a block of stray glyphs; Mullion shows both pictures." },
      { base: "kitty-graphics-claude", caption: "Claude Code reading a PNG in Mullion, with its two image variables set: the picture itself, under the tool call." },
    ],
    notes: [
      "Animation, images positioned relative to other images, and 8- and 16-bit raw formats are not supported. A program that asks for them gets an error reply.",
      "An image given both a width and a height in cells keeps its proportions inside that area instead of stretching to fill it.",
      "An image can be loaded from a file path only on a local drive, never from a network share.",
      "A program that moves the cursor through the Windows console API in the middle of its own upload still cuts that upload off.",
      "Inside a terminal multiplexer, images also need the multiplexer to support them.",
      "The two Claude Code variables have to be in the environment it starts with. Put in the <code>env</code> block of a Claude Code settings file, they had no effect when tried with version 2.1.358.",
    ],
    upstream:
      "Asked in #8389 (2020), and more broadly in #5746. The pull request, #20872, is still open with changes requested, so what upstream merges may differ; the next upstream merge will replace this version with theirs. #20953 is already merged upstream. The cursor query that interrupts long sequences, #19621, is still open there.",
  },

  "close-tab-tooltip": {
    problem:
      "Hovering a tab's close button says <em>Close Tab (Ctrl+F4)</em>. Ctrl+F4 is a TabView accelerator that only works while focus is in the tab strip, and nothing in the default keymap binds it, so the hint names a key that does nothing while you are typing in a pane.",
    how:
      "WinUI's TabView gives the close button a fixed tooltip when the template is applied. When each tab is loaded, and whenever the key bindings change, the tooltip is replaced with <em>Close tab</em>, followed by the key bound to <code>closeTab</code> when there is one. <code>closeTab</code> ships unbound and has no <code>Terminal.*</code> id, so the binding is found by action rather than by id, and one that names a tab index is not counted, since it closes some other tab.",
    steps: [
      "Hover a tab's close button: the tooltip says <em>Close tab</em>.",
      "Bind <code>closeTab</code> to a key (Settings, Actions) and hover it again. The tooltip names that key.",
    ],
    media: [
      { kind: "compare", pending: "before", before: "early-fixes-close-tooltip-before", after: "early-fixes-close-tooltip-after", caption: "Hovering the tab close button with <code>closeTab</code> bound to Ctrl+W: upstream still names Ctrl+F4; Mullion names the binding." },
    ],
    upstream:
      "Open since 2021 as #10109, with four reports closed as its duplicates, and no pull request. Upstream tied it to a WinUI change (microsoft-ui-xaml#4930); this replaces the tooltip from the Terminal side instead.",
  },

  "caption-close-tooltip": {
    problem:
      "Hovering the window's Close button showed two tooltips that said the same thing: the Terminal's own, and a yellow one Windows drew on top of it. Minimize and Maximize showed one each.",
    how:
      "So that Snap Layouts work, an invisible window lies over the caption buttons and tells Windows which button the pointer is on. Telling Windows that the pointer is on Close is enough, by itself, for Windows to draw its own Close tooltip, whatever the window then does with the mouse messages. Only Maximize needs to be a caption button to Windows, for the Snap Layouts flyout, so Close and Minimize are now reported as ordinary client area. Their mouse input comes back as client messages and is mapped to the button under the pointer: hover, press and click work as before. Maximize is unchanged.",
    steps: [
      "Hover the window's Close button and wait a second. One tooltip appears.",
      "Hover Maximize: the Snap Layouts flyout still opens.",
    ],
    media: [
      { kind: "compare", before: "caption-close-tooltip-upstream", after: "caption-close-tooltip", small: true, caption: "Hovering the Close button: upstream shows its own tooltip and a second one from Windows; Mullion shows one." },
    ],
    upstream:
      "Open since 2022 as #12882, with #13359 and #16700 closed as its duplicates, and no pull request. A maintainer traced the regression to the Snap Layouts work in #11680, which is what put the hit-testing window over the buttons.",
  },

  "infobar-follows-pane": {
    problem:
      "When a shell exits with an error, a bar across the window suggests changing the profile's <code>closeOnExit</code>. It stayed after the pane it was about had been closed, over a pane it had nothing to do with, until it was dismissed by hand.",
    how:
      "The connection-state event carries only the control's core, so there was no way back from it to a pane. The subscription now hands the handler the control as well, and the page remembers which panes the bar is showing for. Each one's Unloaded triggers a check, and a pane only counts as closed once no tab in the window holds it, because switching tabs, zooming a pane and splitting one all unload a terminal that is still in use. When none is left, the bar closes. Closing it by hand, and <em>Don't show again</em>, are unchanged.",
    steps: [
      "In a split tab, run <code>exit 1</code> in one pane so the bar appears.",
      "Close that pane with Ctrl+Shift+W. The bar closes with it.",
    ],
    media: [
      { kind: "compare", pending: "before", before: "early-fixes-infobar-before", after: "early-fixes-infobar-after", caption: "After closing the pane whose shell exited with code 1: upstream keeps the termination-behavior bar over the pane that is left; Mullion closes it." },
    ],
    upstream:
      "Open since 2021 as #11607, with no pull request. A maintainer sketched the approach (tag the bar with its pane) without anyone building it.",
  },

  "split-pane-duplicate-command": {
    problem:
      "<code>wt split-pane -D pwsh -c foo</code> duplicated the focused pane and dropped <code>pwsh -c foo</code> without a word. Moving <code>-D</code> after the command only seemed to work because it then became an argument to pwsh.",
    how:
      "A duplicate copies the focused pane's profile and working directory, and the duplicate path never looked at the command line it was given. A command line (respecting <code>appendCommandLine</code>) and a <code>-d</code> directory given with <code>-D</code> now win, as they do on a manual split. Elevation still comes from the copied profile.",
    steps: [
      "In a Mullion pane, run <code>wt -w 0 split-pane -D cmd /k echo duplicated</code>.",
      "The new pane uses the focused pane's profile and directory and runs the echo.",
    ],
    media: [
      { kind: "compare", pending: "before", before: "early-fixes-dup-before", after: "early-fixes-dup-after", caption: "<code>split-pane -V -D -d C:\\Temp\\demo cmd /k echo …</code>: look at the right-hand pane, a plain copy of Command Prompt upstream and the typed command in Mullion." },
    ],
    upstream: "Open since 2024 as #17481, with no pull request.",
  },

  "scroll-marks-after-clear": {
    problem:
      "With scroll marks on, the scrollbar marks each prompt. Clear Buffer erased the text but left its marks, so the scrollbar kept pointing at prompts that were gone.",
    how:
      "Upstream's own fix, <a href='https://github.com/microsoft/terminal/pull/20105'>PR #20105</a>, cherry-picked with its authorship. Clear Buffer removes the marks in the rows it erases.",
    steps: [
      "Turn on <code>showMarksOnScrollbar</code> (<code>autoMarkPrompts</code> is on by default) and run a few commands.",
      "Run <em>Clear buffer</em> from the command palette. The marks go with the text.",
    ],
    settings: [
      { key: "autoMarkPrompts", def: "true", note: "Marks each prompt, which is where the scroll marks come from." },
      { key: "showMarksOnScrollbar", def: "false", note: "Shows those marks on the scrollbar." },
    ],
    media: [
      { kind: "compare", aligned: true, before: "early-fixes-marks-before", after: "early-fixes-marks-after", caption: "The scrollbar after Clear Buffer: upstream still shows marks for the erased prompts; Mullion clears them." },
    ],
    upstream:
      "#20086 is open; its fix, PR #20105, is open too, with changes requested. A maintainer asked for the <code>clear</code>/<code>cls</code> path to be covered too, and the author added it; both commits are here.",
  },

  "settings-accessibility": {
    problem:
      "A screen reader user moves around a page by its landmarks. The Settings page had the navigation pane as one and nothing for the page content, so there was no direct way to jump from the menu to the settings themselves.",
    how:
      "The scroll region that holds whichever settings page is open is marked <code>AutomationProperties.LandmarkType=\"Main\"</code>. UI Automation then reports a main landmark beside the navigation one, and Narrator's landmark navigation (and any screen reader's) can reach it.",
    steps: [
      "Open Settings and start Narrator (Win+Ctrl+Enter).",
      "Press D (Narrator's landmark key) to move between landmarks: the navigation pane, then the main content.",
    ],
    media: [
      {
        kind: "evidence",
        caption: "The landmarks UI Automation reports on the Settings page: only navigation upstream; navigation and main in Mullion.",
        source: "every element of the Settings tab, read for UIA_LandmarkTypePropertyId (30157)",
        columns: ["Landmark", "Control type", "AutomationId"],
        before: {
          label: "Windows Terminal Canary 1.27.2931.0 (upstream)",
          rows: [["Navigation", "Button", "TogglePaneButton"], ["Navigation", "LandmarkTarget", "NavigationBreadcrumbBar"], ["Main", null, null]],
          mark: [2],
        },
        after: {
          label: "Mullion (Test slot)",
          rows: [["Navigation", "Button", "TogglePaneButton"], ["Navigation", "LandmarkTarget", "NavigationBreadcrumbBar"], ["Main", "ScrollViewer", "SettingsMainPage_ScrollViewer"]],
          mark: [2],
        },
        note: "Read with UI Automation from outside the process. No input was sent.",
      },
    ],
    upstream: "Open since 2021 as #12004, one of a batch of accessibility reports against Settings that are still open upstream.",
  },

  "promote-from-tab-row": {
    problem:
      "A new build of Mullion is only useful if it gets installed, and installing it means closing the window your work is in. Without something telling you a build is waiting, and what is in it, the update either gets forgotten or gets taken blind.",
    how:
      "The CI poller stages each successful build beside the live one and writes a marker describing it. The Dev slot reads every marker and, when one is newer than what it is running (compared by build time first, so an older build is never offered), shows it on the tab row. The promote dialog lists every commit between the running build and the staged one, read from the release notes the build was compiled with, with a link to the full comparison on GitHub. Promoting swaps the staged payload into place rather than unpacking over the live one, a named mutex lets only one promotion run at a time, and while the swap waits for windows to close the dialog says which processes it is waiting for and counts down.",
    steps: [
      "Push a commit and let CI build it; the poller stages it within its interval.",
      "The tab row offers the staged build. Open the dialog to read what it adds.",
      "Promote when nothing you mind losing is running. The Terminal restarts on the new build.",
    ],
    media: [
      { kind: "compare", aligned: true, before: "promote-tab-row-before", after: "promote-tab-row-after", caption: "The tab row with a newer build staged: look right of the new-tab dropdown, where upstream shows nothing and Mullion shows the Update button." },
      { base: "promote-dialog-after", caption: "Update pressed: the staged commit and its age, the latest commits each linked to its feature page and upstream issues, and the choice between applying now and on next launch." },
    ],
    notes: [
      "Only the Dev slot offers promotion. The Test slot is refreshed by a script, on purpose, so it never changes under a session that is using it.",
    ],
    upstream: "Not applicable upstream: the Store and winget handle updates there, and nothing in the app says what an update contains.",
  },

  "remote-file-previews": {
    problem:
      "A pane can be working on another machine (a shefrd pane connected to a saved machine), and the paths it prints are paths on that machine. Hovering one looked it up locally and found nothing, or worse, found a different file at the same path. And a <code>file://</code> link naming another host resolved to a network share: hovering it opened an SMB connection to whatever machine a program chose to print, with no click.",
    how:
      "The pane's OSC 7 working-directory report names the machine it is on. With <code>hyperlink.remoteFilePreviews</code> on, a path in such a pane is read from that machine through <code>shefrd machine read</code>, with a five-second limit and the same 1 MiB text cap as local previews, and the card says <em>on &lt;machine&gt;</em>. Separately and always: a <code>file://</code> URI whose host is not this machine or WSL, a bare <code>\\\\server\\share</code> path, a device path, and an image inside a previewed Markdown file that points at another host are all refused before any filesystem call.",
    steps: [
      "Set <code>hyperlink.remoteFilePreviews</code> to true.",
      "In a shefrd pane connected to another machine, list some files and hover one.",
      "The card shows the file's contents from that machine and names it.",
    ],
    settings: [
      { key: "hyperlink.remoteFilePreviews", def: "false", note: "Read paths in a pane that is on another machine from that machine. Text files only." },
    ],
    media: [
      { kind: "compare", pending: true, before: "remote-previews-card-before", after: "remote-previews-card-after", caption: "Hovering a path printed on another machine: upstream has nothing to show; Mullion previews it from that machine." },
    ],
    notes: [
      "The share refusal applies whether or not remote previews are on. Clicking such a link keeps its existing \"not supported\" message.",
    ],
    upstream: "No upstream equivalent. Upstream's file:// handling (#8981, closed) never reached remote hosts, and its hover card does not read files at all.",
  },

  "restored-line": {
    problem:
      "A restored pane ends its old text with a line such as \"Restored\" and a date. The date is when the contents were saved, which can be hours before the restore, and the line does not say so. It is plain text, so it cannot tell you more, and it cannot be turned off.",
    how:
      "The line now reads <code>[Restored · saved …]</code>, with the date and time in your own format. Mullion keeps the two times inside the line, the same way a program attaches an address to a link, so they are saved with the pane and an older line still knows them after the next restart. Pointing at it shows both as ages, with the exact times below. It is not a link: a click does nothing, and it gets no letter when you open links from the keyboard. Lines printed by earlier versions stay plain text.",
    steps: [
      "In Settings → Session Restore, set <em>When Terminal starts</em> to <em>Restore window layout and content</em>.",
      "Close Mullion and open it again.",
      "Point at the <em>Restored</em> line in a pane.",
    ],
    settings: [
      { key: "showRestoredLine", def: "true", note: "Print the line after a restored pane's old text. Applies the next time a pane is restored." },
    ],
    media: [
      { kind: "compare", before: "restored-line-before", after: "restored-line-after", caption: "A pane after a restart: upstream prints a date; Mullion says when the text was saved, and pointing at the line shows how long ago that was." },
    ],
    upstream: "Upstream prints the line since buffer restore arrived (#17113), as plain text with the save time and no setting. No issue asks for more.",
  },

  "session-restore-page": {
    problem:
      "Session restore's settings were scattered across the bottom of the Startup page, and the save interval was in whole minutes: five minutes was the least you could lose to a crash.",
    how:
      "The nine settings that make up session restore now have their own page, second in the navigation. <em>When Terminal starts</em> appears on both pages, since it decides whether anything is restored at all, and everything under it greys out together when restoring is off, not just the first level. Pane contents are saved on a seconds clock, <code>bufferPersistIntervalSeconds</code>, from 5 seconds to 4 hours, and the page draws what each interval costs. A value saved under the old minutes key is carried over as minutes × 60.",
    steps: [
      "Open Settings → Session Restore.",
      "Set <em>When Terminal starts</em> to restore the previous session.",
      "Pick a save interval and read its cost in the chart beside it.",
    ],
    settings: [
      { key: "persistBufferPeriodically", def: "true", note: "Save pane contents on a timer, not only on a clean exit." },
      { key: "bufferPersistIntervalSeconds", def: "300", note: "How often, in seconds: 5 to 14,400." },
    ],
    media: [
      { kind: "compare", before: "session-restore-page-before", after: "session-restore-page-after", caption: "Where session restore lives: one dropdown at the top of Startup upstream; a page of its own in Mullion." },
    ],
    upstream: "Upstream restores buffer contents (#961) and has an open PR to save them periodically (#19805), in minutes. Neither gives restore a page.",
  },

  "session-resume": {
    problem:
      "Close the terminal and the work is gone. Upstream can put the windows, tabs and splits back, and can even repaint what was on screen, but every pane comes back as a fresh shell: the agent you had a two-hour conversation with, the multiplexer holding six sessions, the dev server — all of them are simply not running any more. Restoring the furniture is not the same as restoring the work.",
    how:
      "Shortly before the layout is written out, every pane is asked what it is running right now. Windows panes are read from the process tree, taking the first thing the shell launched — not the deepest, because an agent spawns a child per MCP server and the deepest descendant is one of those. WSL panes cannot be read that way at all, since none of their processes are Windows processes; instead one probe runs inside each distro and matches panes by the WT_SESSION identifier the terminal already puts into every pane's environment. That probe never runs twice at once, runs at most every 30 seconds, backs off up to five minutes while a distro is not answering, and has its whole process tree (console host included) killed after ten seconds, so a wedged WSL cannot pile up hung processes; panes it could not ask about keep their last answer. The answer is stored in the same persisted layout the panes are restored from, so it travels with the profile, the working directory and the split geometry. On the next start it is typed into the pane rather than launched as its command line — launching it would make the agent the pane's root process, so the pane would close the moment it exited, instead of leaving you the shell it was actually running in.",
    steps: [
      "Turn on <code>Restore window layout and content</code> under Settings → Session Restore. Resume rides on the persisted layout, so without it there is nothing to attach a command to.",
      "Leave <code>Resume coding agents</code> and <code>Resume session multiplexers</code> on. Anything else you want back — a dev server, a watcher — goes in <code>Also resume these programs</code> by name.",
      "Open a pane and start something: a coding agent, or <code>tmux new-session -s demo</code>.",
      "Close the terminal, or kill it outright. Contents are saved on a timer, so an ungraceful end costs you the process but not the history.",
      "Reopen. The pane returns on its own profile, in its own directory, running what it was running — and a notice names what came back.",
    ],
    settings: [
      { key: "resumeAgents", def: "true", note: "Reopen a known agent's conversation, keeping its original flags." },
      { key: "resumeMultiplexers", def: "true", note: "Reattach to shefrd, herdr, tmux, screen or zellij." },
      { key: "resumeExtraPrograms", def: "[]", note: "Extra program names to re-run exactly as they were found." },
      { key: "resumeExcludedPrograms", def: "[]", note: "Never resume these. Beats every setting above." },
      { key: "resumeSessionNotification", def: "\"toast\"", note: "silent, toast, or confirm — which lists what it would resume and waits." },
      { key: "persistBufferPeriodically", def: "true", note: "Save pane contents on a timer so a crash doesn't take the scrollback." },
      { key: "bufferPersistIntervalSeconds", def: "300", note: "How often that happens, from 5 seconds to 4 hours. An older <code>bufferPersistIntervalMinutes</code> is read as minutes and carried over." },
    ],
    media: [
      { kind: "video", base: "resume-restore", caption: "A tmux session running, the terminal killed outright, and the pane coming back attached to it. Recorded in one take across the restart." },
      { base: "resume-toast", caption: "After the restart: the notice names what was resumed, and it is the attach form — not the command the session was first created with." },
      { base: "resume-settings", caption: "The settings, under Session Restore. Agents and multiplexers are separate switches, with lists for anything else." },
      { base: "resume-restored-buffer", caption: "A pane that resumed nothing keeps its scrollback instead, marked with when it was saved." },
    ],
    notes: [
      "A pane that reopens an agent conversation deliberately does <em>not</em> repaint its saved scrollback — the agent redraws its own history, and doing both would show the same transcript twice.",
      "Multiplexer-owned processes are skipped on purpose. shefrd, tmux, screen and zellij mark the processes they run, and those belong to the daemon, which restores them itself; resuming them here too would start a second copy of everything inside.",
      "Claude Code never comes back in a conversation that may belong to another pane. Mullion opens the one Claude Code recorded for that pane, or the one on its command line, or the only one in its folder that was written since it started and that no other pane has open. When none of these is certain, it starts Claude Code without a conversation, and leaves out <code>--continue</code> and the opening prompt too: the first would open the newest conversation in the folder, the second would be sent again.",
      "Only agents whose resume syntax is actually known are in the table. Guessing a flag produces a command that fails at restore, which is worse than getting a shell — anything unlisted can still be named in <code>resumeExtraPrograms</code>.",
    ],
    upstream:
      "Restoring buffer <em>contents</em> is upstream's (microsoft/terminal#961, implemented in #16598). Restoring the running process is not: they closed that thread with \"restoring the actual state of the running executable might be impossible\" and deliberately stopped at the text. Saving contents periodically rather than only on a clean exit is an open upstream PR (#19805) that has sat since January.",
  },

  "outside-control": {
    problem:
      "A program outside the terminal can read a tab, type into it and run actions in it. That is what lets a script start your tests, or one coding agent hand work to another. It also means any program that runs as you could type a command into your shell, and you would find out afterwards at best.",
    how:
      "Mullion asks before a program types into a tab, runs an action or brings a tab to the front. The question hangs from a badge in the tab row, and the tab it is about gets a line under its name. It shows the program, the reason it gives, in a frame that says whose words they are, then the tab and the whole text or action.</p><p>A program can also say who started it, and the question shows that under the reason: you and what you pressed, or an agent session by its name and folder. If the program doesn't say, the question says so. It is a claim like the reason, and nothing is decided by it.</p><p>You answer for that program: <em>Allow once</em>, <em>Always allow</em>, always but only in this tab, for 1 hour, or <em>Block</em>. Another choice allows everything from every program for 1 hour. The × refuses this one request. An action that closes or restarts a tab can only be allowed once at a time, because nobody has seen yet what it would end the next time.</p><p>Reading doesn't ask: a program that lists your tabs or reads one is allowed and shows up in the list. A program that wants to bring a tab to the front that is in front already gets its yes without a question, because nothing changes.</p><p>If you don't answer within 60 seconds, the request is refused. The card then says so, and that nothing was done, and has <em>Allow next time</em>: the same request goes through once, until midnight. It closes after 8 seconds in front of you, or as soon as you type or click elsewhere, and the badge counts what was refused. If you haven't touched the keyboard or mouse for 5 minutes, or the PC is locked, a request is refused at once.</p><p>The question never takes the keyboard, and a button that allows something works only after the question has been on screen for 0.7 seconds, so a click meant for something else doesn't say yes. If a press came too soon, or while another window was in front, the card says so and you press again.",
    steps: [
      "Open Settings → Outside control and press <em>Show me a test question</em>. It asks to type one harmless line.",
      "Read who asks, why, in which tab and for what. Open <em>Details</em> to see what Windows confirms about the program and what it could have made up.",
      "Answer. The arrow beside <em>Always allow</em> has the other ways: only in this tab, for 1 hour, or everything for 1 hour.",
      "Press the badge in the tab row for the latest requests and what became of each. <em>Show all in Activity</em> has the full record, with <em>Allowed</em> and <em>Refused</em> above it. Press a row for the reason, the result and who started it.",
      "Change your mind in Settings → Outside control: every program you answered for is there, with what it may do. Take back a yes or a key, or unblock it.",
      "To go to a waiting question from the keyboard, press <kbd>Ctrl+Shift+Y</kbd>. Tab moves between the answers, Esc goes back to the shell.",
    ],
    settings: [
      { key: "controlPipe", def: "true", note: "Let other programs reach Mullion at all. Set false and none can, and nothing asks." },
      { key: "experimental.controlPipeAsks", def: "true", note: "Ask before a program types, runs an action or brings a tab to the front. Set false and every program that runs as you may do all of it without a question." },
    ],
    media: [
      { kind: "compare", aligned: true, before: "outside-control-upstream", after: "outside-control", caption: "The same script wants to type a command into another tab. Windows Terminal (1.25.3551) has no way for it to ask, so nothing happens. Mullion shows you the reason and the command, and waits." },
      { base: "outside-control-tab", caption: "The tab the question is about has a line under its name, and the badge counts what waits." },
      { base: "outside-control-first", caption: "The first time, a card shows which programs did something from outside in the last 30 days, so you can keep the ones you trust. Scripts are folded below, because they can only be allowed when they ask. The programs here are examples." },
      { base: "outside-control-refused", caption: "Nobody answered in time. The card says that the request was refused and nothing was done, and can let the same request through the next time." },
      { base: "outside-control-reason", caption: "An agent session asks, and the last line of the reason names it. The reason can have lists, code and bold words. A link shows its real address and can't be pressed. Pictures are left out and nothing is loaded." },
      { base: "outside-control-details", caption: "Details keeps apart what Windows confirms and what the program could have made up. A script's name is in quotes, because it is only what the script says." },
      { base: "outside-control-several", caption: "Two programs at once: the second waits below, with its own time. The first says it started by itself. It can't keep a key, so it can be allowed once or for an hour." },
      { base: "outside-control-list", caption: "The list under the badge: every request was allowed or refused, and it says by whom or why. The one for a tab that was in front already didn't ask." },
      { base: "outside-control-activity", caption: "The same in Settings → Activity, with Allowed and Refused to choose from. The open row says why the program asked, how it ended and who started it." },
      { base: "outside-control-settings", caption: "Settings → Outside control: the programs you answered for, and what each may do." },
    ],
    notes: [
      "<b>What this does not protect against.</b> It stops a program from using Mullion's pipe without you knowing. It is no wall between programs that run as you, because Windows doesn't separate those. Such a program can still press keys and click like you, change Mullion's settings file or its saved answers and so allow itself anything, or read and use a key that another program keeps.",
      "An allowed program acts for whoever controls it. Another program can load itself into it, or tell it what to do if it is one that follows orders, such as an editor.",
      "Who started a request is a claim too. A program can say it was you, so read what it wants to do before you allow it.",
      "An agent Mullion knows, such as Claude Code or Codex, has its own mark. The program Windows confirms is the small icon in the corner.",
      "A name in quotes is a claim. A script you blocked by name can come back under another one. It is then asked about again, not refused.",
      "A program that runs as administrator or as another user is outside of this altogether.",
      "A yes is a yes to what was shown. Mullion doesn't look into what the shell does with the text.",
      "Starting Mullion with a command line, such as <code>mullion -w 0 new-tab</code>, isn't asked about. It opens a tab in the window that is there, as Windows Terminal does.",
      "Windows can tell one program from another, but not one PowerShell, Python or Node script from the next. So <em>always</em> for a script comes as a key: Mullion gives it one, and whoever shows that key may do what you allowed. A script that can't keep a key is offered an hour instead, and that hour covers every script of its kind in that tab.",
      "<em>Always</em> for an action means that action with exactly those arguments. A program's own file is remembered with its publisher, or with its content if it isn't signed, so a changed file asks again.",
      "When Mullion isn't in front, its taskbar button flashes. In Settings that can be a notification or nothing, and the wait can be 30 seconds to 5 minutes.",
      "The first time, Mullion shows the programs that typed, ran an action or brought a tab to the front in the last 30 days. The ones it can tell from others have a tick box, so those you trust can stay allowed in one go, for what they did before. Scripts can only be allowed when they ask. Your answers are kept in <code>outside-control.json</code> beside <code>settings.json</code>.",
      "Everything a client has to know, and the full list of what this can't stop, is in <a href='https://github.com/aylith-labs/mullion/blob/main/doc/control-pipe.md#asking-first'><code>doc/control-pipe.md</code></a>.",
    ],
    upstream:
      "Windows Terminal has nothing to ask about, because no program can type into its tabs from outside. The request for it (#9368) and a finished implementation (PR #20106) were both declined in April 2026: any application on the PC could have put input into a running terminal, with nothing to check who it was. PR #20461 (<code>wtcli</code>) leaves input out on purpose. Mullion has the feature and puts a question in front of it.",
  },

  "control-pipe": {
    problem:
      "Automating a terminal from outside usually means faking keystrokes at the window that happens to have focus. That breaks the moment focus moves, races anything else typing, and cannot read back what a pane actually printed. Upstream's own automation surface additionally cannot see into a pane running inside WSL.",
    how:
      "Each Mullion process serves one named pipe for all its windows, <code>\\\\.\\pipe\\wt-control-&lt;pid&gt;</code>, speaking newline-delimited JSON. The core operations are <code>ping</code>, <code>list-panes</code>, <code>capture-pane</code> and <code>send-input</code>; <code>focus-pane</code> and <code>run-action</code> came later. <code>run-action</code> takes an action exactly as <code>settings.json</code> spells it, read by the settings model's own parser, and runs it in the named pane as if its key had been pressed, without raising the window. It must name text the pane is showing, so a stale address does nothing, and it refuses the few actions that would open a window, run a modal loop, elevate or write the settings file. The pipe is created with a DACL granting the current user's SID and nothing else, and rejects remote clients. It cannot change settings, and every request is recorded. With <a href='feature.html?id=outside-control'>Outside control</a>, on by default, Mullion asks you before a program types, runs an action or brings a tab to the front; listing and reading don't ask.",
    steps: [
      "Leave <code>controlPipe</code> on (it is by default), or set it to false to close the pipe entirely.",
      "Find the pipe: it is named after the Terminal process id, so a client can enumerate <code>\\\\.\\pipe\\wt-control-*</code> and talk to every Terminal running.",
      "Send <code>{\"op\":\"list-panes\"}</code> to see every window, tab and pane, with the process each is running.",
      "Send <code>{\"op\":\"capture-pane\",\"pane\":\"1.0.0\",\"lines\":20}</code> to read back what that pane printed.",
      "Send <code>{\"op\":\"send-input\",\"pane\":\"1.0.0\",\"text\":\"...\"}</code>, then <code>\"\\r\"</code> as a second call, to type into it. With Outside control the answer comes once you have said yes or no, so wait at least 60 seconds for it. A yes covers the Enter that follows.",
      "Send <code>{\"op\":\"run-action\",\"pane\":\"1.0.0\",\"requireContains\":\"...\",\"action\":\"clearBuffer\"}</code> to run an action in that pane, as long as it still shows that text; nearly any action <code>settings.json</code> can bind works, with its arguments as an object.",
    ],
    settings: [
      { key: "controlPipe", def: "true", note: "Serve the pipe. Set false to turn it off completely." },
      { key: "experimental.controlPipeAsks", def: "true", note: "Ask you before a program types, runs an action or brings a tab to the front." },
    ],
    media: [
      { kind: "compare", before: "control-pipe-list-upstream", after: "control-pipe-list", caption: "list-panes: every window, tab and pane, and what each one is running." },
    ],
    notes: [
      "The Enter goes as its own call, never combined with the text. A single write containing both is read by some TUIs as a bulk paste and never submits.",
      "<code>send-input</code> takes an optional <code>requireContains</code>, re-checked atomically with the write. If the pane's screen no longer contains that string, nothing is written — which is what makes a command typed into the wrong shell impossible when tabs get reordered mid-flight.",
    ],
    upstream:
      "Microsoft considered this capability twice — issue #9368 and PR #20106 — and passed on both. For <code>run-action</code> the nearest upstream ask is #9994, running actions from <code>wt.exe</code>, which is still open; nothing upstream runs an action against a window that is already open.",
  },

  "agent-skill": {
    problem:
      "The control pipe lets a coding agent reach another session's pane, but an agent only uses what it knows about. Each one had to be taught the protocol, the rule that Enter goes as its own write, and how not to type into the wrong tab, and the copy of that know-how lived on one machine, out of step with the Mullion it described.",
    how:
      "The skill lives in the repo (<code>skills/mullion</code>) and ships in the package: a <code>SKILL.md</code> saying when and how to use the pipe, <code>mullion-pipe.ps1</code> for Windows PowerShell 5.1 or 7, and <code>mullion-pipe</code> for WSL, which hands each request to <code>powershell.exe</code> since WSL cannot open a Windows pipe. Two pipe requests serve it: <code>skill</code> answers with <code>SKILL.md</code> exactly as this Mullion carries it, and <code>install-skill</code> copies the folder into every Claude Code config folder it finds (<code>~/.claude</code> and each folder in <code>~/.claude-profiles</code>, in the Windows profile and in each WSL distribution), replacing what was there and reading every copy back. <code>ping</code> says where the skill is, so an agent that has never seen the pipe can find it. Nothing installs on its own.",
    steps: [
      "With Mullion running, run the script Mullion ships, from PowerShell: <code>&amp; \"&lt;Mullion's install folder&gt;\\Skills\\mullion\\scripts\\mullion-pipe.ps1\" install-skill</code>. Any copy of the script works, including one in a checkout of the repo.",
      "It lists each folder it installed to, and any it skipped with the reason.",
      "Start a new agent session. Ask it to read or message a pane in Mullion; it picks up the <code>mullion</code> skill.",
      "After updating Mullion, run <code>install-skill</code> again to bring the installed copies up to date.",
    ],
    settings: [
      { key: "controlPipe", def: "true", note: "Both requests go through the control pipe, so it has to be on. With <a href='feature.html?id=outside-control'>Outside control</a>, <code>install-skill</code> asks you first." },
    ],
    media: [
      {
        kind: "evidence",
        caption: "The same three requests to a Mullion built before the skill and to one built with it: ping now points at the skill, and skill and install-skill exist.",
        source: "one request per line to \\\\.\\pipe\\wt-control-<pid>, each with a reason and caller",
        columns: ["Request", "Answer"],
        before: {
          label: "Mullion before this change (Dev slot)",
          rows: [
            ["ping", "{\"ok\":true,\"pid\":81676,\"version\":2,\"windows\":[1]}"],
            ["skill", "{\"error\":\"bad-request\",\"ok\":false}"],
            ["install-skill", "{\"error\":\"bad-request\",\"ok\":false}"],
          ],
          mark: [1, 2],
        },
        after: {
          label: "Mullion (Test slot, build 8438aafb8)",
          rows: [
            ["ping", "{\"ok\":true,\"pid\":53664,\"skill\":\"send {\\\"op\\\":\\\"skill\\\"} for the agent skill that drives this pipe; skip it if you already have the mullion skill\",\"version\":2,\"windows\":[1]}"],
            ["skill", "{\"name\":\"mullion\",\"ok\":true,\"text\":\"---\\nname: mullion\\ndescription: Use to reach a tab or pane in Mullion (a Windows Terminal fork) from ou…\"}"],
            ["install-skill", "{\"installed\":[…8 folders…],\"ok\":true,\"skipped\":[…2 folders…]} (below)"],
          ],
          mark: [0, 1, 2],
        },
        note: "Upstream has no pipe to ask, so the before side is Mullion without this change. The skill answer is cut here; in full it is the 4,311-byte <code>SKILL.md</code>, identical to the source.",
      },
      {
        kind: "evidence",
        caption: "install-skill on this machine: every Claude Code config folder in Windows and two WSL distributions, with the two profiles whose skills folder is a link to ~/.claude/skills left alone.",
        source: "mullion-pipe.ps1 install-skill, answered by the Test slot (build 8438aafb8)",
        columns: ["Folder", "Result"],
        after: {
          label: "Mullion (Test slot)",
          rows: [
            ["C:\\Users\\user\\.claude\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\automation\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\personal\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\stith-assistant\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\work\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\work-connectors\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Debian\\home\\user\\.claude\\skills\\mullion", "installed"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\aylith-api\\skills\\mullion", "skipped: skills folder is a link to another folder"],
            ["\\\\wsl.localhost\\Ubuntu\\home\\user\\.claude-profiles\\personal-api\\skills\\mullion", "skipped: skills folder is a link to another folder"],
          ],
          mark: [8, 9],
        },
        note: "Each installed copy was compared with <code>skills/mullion</code> afterwards and matched byte for byte. In the same run, <code>skill</code> printed a <code>SKILL.md</code> identical to the source, and <code>ping</code> answered with <code>\"skill\":\"send {\\\"op\\\":\\\"skill\\\"} for the agent skill that drives this pipe; skip it if you already have the mullion skill\"</code>.",
      },
    ],
    notes: [
      "The WSL script is run as <code>bash &lt;path&gt;/mullion-pipe</code>, so it works whether or not the copy kept its executable bit.",
      "A pane id such as <code>1.1.0</code> can exist in two Mullion processes at once, so <code>list</code> prints the process too and every command accepts <code>&lt;terminal&gt;:&lt;pane&gt;</code>.",
      "Reaching a WSL home starts that distribution if it was stopped. Docker Desktop's distributions are skipped.",
      "The unit tests pin the printed text and the installed files to <code>skills/mullion</code>, and CI checks both packaged slots carry an identical copy.",
    ],
    upstream:
      "Nothing comparable upstream. Their automation work (#19818, PR #20461 <code>wtcli</code>) lists sessions and reads buffers over COM and leaves input out; it ships no guidance for agents.",
  },

  "link-card": {
    problem:
      "The hover card for a link could open past the edge of the window, so the thing you hovered to read was partly off screen — worst exactly when a pane was narrow, which is when you most need to know where a link goes.",
    how:
      "The card is measured against the actual viewport rather than only the configured maximum width, then flipped horizontally as well as vertically when there is no room on the preferred side, and finally clamped on both axes. It also resolves what the link will actually open, which for a WSL pane means turning a POSIX path into the <code>\\\\wsl.localhost\\&lt;distro&gt;</code> path Windows can follow.",
    steps: [
      "Hover any link in a pane. The card appears near the cursor.",
      "Narrow the pane, or hover a link near the right edge, and the card flips to the side with room rather than overflowing.",
      "In a WSL pane, hover a bare absolute path such as <code>/home/you/notes.md</code> — it resolves to the Windows path that opens it.",
    ],
    settings: [
      { key: "hyperlink.tooltipShowDelay", def: "250", note: "Milliseconds before the card appears." },
      { key: "hyperlink.tooltipHideDelay", def: "400", note: "Milliseconds before it goes away." },
      { key: "hyperlink.tooltipMaxWidth", def: "640", note: "Cap on the card's width, further limited by the pane." },
    ],
    media: [
      { kind: "compare", aligned: true, before: "link-card-hover-upstream", after: "link-card-hover", caption: "Hovering an OSC 8 link to a file in WSL: upstream's tooltip shows the raw file:/// URI and asks for Ctrl+Click; Mullion's card shows the file itself, with the actions that were previously buried in a right-click menu." },
    ],
    notes: [
      "The next card is a page of its own: <a href=\"feature.html?id=one-line-card\">Links answer in one line, and open into a full card</a>.",
      "Links already on screen keep their card after a settings reload: a theme switch, a save from the Settings tab, an edit to settings.json, or focus moving to a pane with an unfocused appearance. Each of these re-applies the colour scheme, which also asked the scrollbar to redraw its marks. That request threw away every link found on screen, and only new output, a resize or a scroll found them again. Upstream has the same code, so there an on-screen URL loses its underline and Ctrl+Click the same way.",
    ],
  },

  "wsl-links": {
    problem:
      "A path printed inside WSL means nothing to Windows. Click <code>/home/you/notes.md</code> and Windows looks for a folder called <code>home</code> at the root of your system drive, finds nothing, and the click does nothing — even though the file is right there and openable.",
    how:
      "The distro is worked out from the profile's own launch command, so a Debian pane resolves as Debian rather than as whichever distro happens to be the default. A POSIX path is then rewritten to <code>\\\\wsl.localhost\\&lt;distro&gt;\\…</code>, which Windows can open directly. Paths that already make sense to Windows — a drive letter, a UNC path, <code>/mnt/c/…</code> — are left alone, because they resolve without needing to know the distro at all.",
    steps: [
      "In a WSL pane, print a path: <code>ls -d ~/Documents</code>, or anything that emits an absolute path.",
      "Hover it. The card shows the <code>\\\\wsl.localhost\\…</code> path it will actually open.",
      "Click it. Explorer opens the real file, inside the distro.",
    ],
    settings: [
      { key: "hyperlink.remoteFilePreviews", def: "false", note: "In a pane whose OSC 7 says it is on another machine (a shefrd pane showing a saved machine), read its paths from that machine through <code>shefrd machine read</code> instead of looking them up in WSL. The card says <em>on &lt;machine&gt;</em>; text files only, and a quiet <em>Preview unavailable</em> when the machine is not connected." },
    ],
    media: [
      { kind: "compare", aligned: true, before: "link-card-hover-upstream", after: "link-card-hover", caption: "Hovering a file inside WSL: upstream shows only the file:/// URI as written; Mullion finds the file through this pane's distribution and shows what is in it." },
    ],
    notes: [
      "Resolution is deliberately gated on the pane really being WSL. Without that, a Windows program printing <code>file:///etc/hosts</code> into a PowerShell tab would silently resolve against whichever distro is default.",
    ],
  },

  "plain-click": {
    media: [
      { kind: "compare", aligned: true, before: "plain-click-hover-upstream", after: "plain-click-hover", caption: "Hovering a URL: upstream's tooltip says Ctrl+Click to follow link; Mullion's card asks for no modifier, because a plain click follows it, and has buttons to copy the link and to open it." },
    ],
    problem:
      "Opening a link meant Ctrl+clicking it, and inside anything using the mouse — tmux, an editor, a TUI — links stopped being clickable at all, because the application had taken the mouse.",
    how:
      "A plain click follows a link. When an application has requested mouse reporting, the click still reaches the application as it must, but a link under the cursor is recognised first, so both behaviours coexist instead of one shutting the other out.",
    steps: [
      "Click any URL in a pane — no modifier.",
      "Start something that captures the mouse, such as <code>tmux</code>, print a URL inside it, and click that too.",
    ],
  },

  "slack-links": {
    problem:
      "Tools that emit Slack-style links write them as <code>&lt;https://example.com|the label&gt;</code>. Plain URL detection allows a pipe inside a URL, so the link it found was <code>https://example.com|the</code>: the address with the first word of the label stuck to it.",
    how:
      "The bracketed form is recognised as one link, from the opening bracket to the closing one, label included. Hovering or clicking anywhere on it uses the URL before the pipe; the text on screen stays exactly as the program printed it.",
    steps: [
      "Print one: <code>printf '&lt;https://example.com|the label&gt;\\n'</code>.",
      "Hover any part of it, label included: the card shows <code>https://example.com</code>, and clicking opens it.",
    ],
    media: [
      { kind: "compare", aligned: true, before: "slack-links-upstream", after: "slack-links", caption: "A Slack-style link, a URL and a label split by a pipe: upstream's match runs through the pipe into the label (…/4182|deploy); in Mullion it is one link from bracket to bracket, and the card shows the URL before the pipe." },
    ],
  },

  "color-schemes": {
    problem:
      "The terminal can already use one scheme in light mode and another in dark, but only if you write the pair into settings.json by hand. The Settings UI offers a single scheme, so choosing one there replaces the pair.",
    how:
      "The colour scheme row under Profiles → Appearance offers a light and a dark scheme side by side and writes them as a <code>{ light, dark }</code> pair. The terminal picks whichever matches the app theme and re-picks when it changes, with no restart; that part is upstream's.",
    steps: [
      "Open Settings → a profile (or Defaults) → Appearance, and tick <strong>Separate light and dark mode</strong> in the colour scheme row.",
      "Choose a scheme for each, then Save. The file now holds <code>\"colorScheme\": { \"light\": \"…\", \"dark\": \"…\" }</code>.",
      "Change the Windows appearance setting. The pane follows immediately.",
    ],
    settings: [
      { key: "profiles.defaults.colorScheme", def: "—", note: "A scheme name, or a <code>{ light, dark }</code> pair." },
      { key: "theme", def: "\"system\"", note: "This fork follows the OS by default; upstream ships \"dark\"." },
    ],
    media: [
      { kind: "compare", before: "color-schemes-settings-upstream", after: "color-schemes-settings", caption: "Profiles → Defaults → Appearance: upstream has one Color scheme picker, so in dark mode the preview stays One Half Light; Mullion has Dark and Light pickers under Separate light and dark mode, and the preview follows the theme." },
    ],
  },

  "defaults": {
    media: [
      { kind: "compare", pending: true, before: "defaults-first-run-upstream", after: "defaults-first-run", caption: "A fresh settings file: upstream defaults beside Mullion's quieter ones." },
    ],
    problem:
      "Three small things that go wrong often enough to matter: the mouse wheel changing font size or window opacity when a modifier was still held, being asked whether to close all windows when only one is open, and having no quick way to look up selected text.",
    how:
      "Selected text can be searched with your default engine. The wheel no longer rebinds itself to zoom or opacity. Quitting with a single window open just quits.",
    steps: [
      "Select some text and use the search action.",
      "Scroll with a modifier held — the font stays where you put it.",
    ],
  },

  "window-persist": {
    media: [
      { kind: "compare", pending: true, before: "window-persist-reopen-upstream", after: "window-persist-reopen", caption: "Close a window and open a new one: upstream opens at the default position; Mullion opens where the last one was." },
    ],
    problem:
      "Every new window opened wherever Windows felt like putting it, so a window you had sized and placed came back somewhere else.",
    how:
      "Position and size are remembered per window and restored on the next open. This is tracked separately from tab persistence, so it works whether or not you restore layouts.",
    settings: [
      { key: "rememberWindowGeometry", def: "true", note: "Reopen a window where it was, at the size it was." },
    ],
    upstream: "Requested upstream as microsoft/terminal#12633.",
  },

  "icons": {
    media: [
      { kind: "compare", pending: true, before: "icons-jumplist-upstream", after: "icons-jumplist", caption: "The taskbar jump list for profiles with web icons: blank in upstream; drawn from a local copy in Mullion." },
    ],
    problem:
      "A profile icon pointing at an http(s) URL made settings load wait on the network, and a profile using a glyph or emoji icon showed up in the jump list as a blank tile.",
    how:
      "Remote icons are fetched once and cached locally, so later loads never touch the network. Glyph and emoji icons are rasterised into real icon files for the jump list, and refreshed when a new build is deployed.",
  },

  "slot-system": {
    problem:
      "Running two builds of the same app side by side, one disposable and one you actually work in, means constantly answering \"which one is this?\" — and getting it wrong means testing in the window holding your live sessions.",
    how:
      "A badge in the tab row names the slot. Clicking it copies the build details. The About dialog carries the commit and build time, and when a newer build has been staged a banner says so, names it, and offers to promote it.",
    media: [
      { kind: "compare", before: "slot-badge-upstream", after: "slot-badge", caption: "The tab-row badge naming the slot." },
    ],
  },

  "distinct-identity": {
    media: [
      { kind: "compare", pending: true, before: "distinct-identity-launch-upstream", after: "distinct-identity-launch", caption: "Launching the test build while the live one is open: upstream branding hands it off to the live window; Mullion opens a window of its own." },
    ],
    problem:
      "Windows runs one instance per app identity. The disposable test build shared an identity with the live one, so launching it silently handed off to the live window — you thought you were testing, and you were running the other build's code in the window holding your real work.",
    how:
      "Each slot has its own package identity, so its window class and single-instance mutex differ. The disposable build opens as itself, beside the live one.",
    notes: [
      "Two accepted limits: the test slot declares fewer COM registrations, so no default-terminal handoff or Explorer verb; and its <code>wt.exe</code> path resolution points somewhere that doesn't exist, because that check matches the dev identity by name.",
    ],
  },

  "auto-promote": {
    media: [
      { kind: "compare", pending: true, before: "auto-promote-verdict-upstream", after: "auto-promote-verdict", caption: "Promoting with a window open: without the idle check the promotion waits on you; with it, an idle window is closed and the build goes in." },
    ],
    problem:
      "Installing a staged build means closing the window it would replace. Doing that blind can discard live sessions; asking every single time, even when the window is empty, is friction for nothing.",
    how:
      "A read-only check inspects what is actually running under the production build. It allows an unattended promote in exactly two cases: nothing running at all, or a single window with a single pane whose foreground process is a session multiplexer — where the work lives in the multiplexer's own server and survives the window closing. Anything else, including anything ambiguous, fails closed and asks.",
    notes: [
      "An empty slot is treated as the case needing the <em>most</em> care, not the least: nothing fails, nothing warns, and the next launch silently runs whatever was written there.",
    ],
  },

  "ci-poll": {
    problem:
      "Finding out that a new build exists meant remembering to go and look.",
    how:
      "A scheduled task fetches the newest successful build and stages it, so the update offer appears on its own. Staging is automatic; installing stays a deliberate action.",
    settings: [
      { key: "ciPollIntervalMinutes", def: "15", note: "How often to check. 0 never checks." },
    ],
    media: [
      { kind: "compare", before: "ci-poll-setting-upstream", after: "ci-poll-setting", caption: "The top of Settings → Compatibility: upstream's first group ends at Width of ambiguous characters; Mullion adds CI build update poll interval (minutes) below it, marked ◆ as a fork setting." },
    ],
    notes: [
      "The check runs genuinely hidden. On a machine where Windows Terminal is the default terminal host, a hidden console process still gets a Terminal window created for it before the hide request applies — so these launches go through a wrapper that avoids that handoff entirely.",
    ],
  },

  "ci-tests": {
    media: [
      {
        kind: "evidence",
        caption: "One push to main, as CI ran it: the highlighted rows are the build, the two unit suites that gate it, and the one artifact that carries both slots.",
        source: "gh run view 39949539634 --repo aylith-labs/mullion --json jobs",
        columns: ["Step", "Result", "Time"],
        after: {
          label: '<a href="https://github.com/aylith-labs/mullion/actions/runs/39949539634">aylith-labs/mullion · build.yml</a> · push of <a href="https://github.com/aylith-labs/mullion/commit/9b415976249fe53729c35f77d0c2b2d79723b870"><code>9b41597</code></a> · success in 44m 31s',
          rows: [
            ["Promotion helper regression tests", "success", "12s"],
            ["Settings model consistency", "success", "1s"],
            ["XAML comments · XAML resource keys", "success", "2s"],
            ["Native file preview preflight", "success", "44s"],
            ["Release notes", "success", "35s"],
            ["Restore and build", "success", "39m 29s"],
            ["Unit tests (Types, Control)", "success", "8s"],
            ["Unit tests (SettingsModel, diagnostic only)", "success", "2m 28s"],
            ["Upload artifact: dev-payload (both slots, 17.8 MB)", "success", "5s"],
            ["Collect and upload symbols", "success", "18s"],
          ],
          mark: [5, 6, 8],
        },
        note: "Fetch-CIBuild.ps1 then stages dev-payload into dev-staged-ci (muld) and test-staged-ci (mult).",
      },
    ],
    problem:
      "Builds were made on the developer machine. A warm build tree runs to tens of gigabytes, every worktree pays for its own copy, and nothing verified a build except opening it.",
    how:
      "CI restores, builds, runs the unit suites that pass cleanly, packages both slots, and uploads them as one artifact. A fetch script stages both halves locally. The same deploy script produces the payload in CI as on a developer machine, so the two paths cannot drift.",
    notes: [
      "Green means it compiled, packaged and passed those two suites — not that any behaviour was confirmed. Anything involving the UI still needs a run in the disposable slot.",
    ],
  },

  "tab-session-card": {
    problem:
      "With a dozen agents in a dozen tabs, a tab's tooltip gave you its title and nothing else. To learn which project a session belongs to, or how long ago it stopped, you had to switch to it.",
    how:
      "When the pointer rests on a tab, Mullion works out which agent session runs in it and asks Stith about that session, the same way it does for a hovered <code>stith://session/&lt;id&gt;</code> link. The card is drawn by the same view, so the fields you ticked for the integration are the fields you see. For Claude Code the session comes from the record it keeps for its own process, so a tab keeps the right card after you start a new conversation in it.",
    steps: [
      "Turn the Stith integration on in Settings → Integrations.",
      "Start an agent in a tab, then rest the pointer on the tab.",
      "Move onto the card to use its buttons: open the session in your browser, copy its link, or show it in a pane.",
      "Press <code>Show Stith page</code>. The session's page opens in the card, which now stays until you press <code>Close</code> or <code>Escape</code>.",
    ],
    media: [
      { kind: "compare", pending: true, before: "tab-session-card-upstream", after: "tab-session-card", caption: "The pointer on a tab with a Claude Code session: upstream shows the profile, the title and a shortcut; Mullion shows what Stith knows about the session." },
    ],
    notes: [
      "A tab without an agent session keeps its plain tooltip, and so does one that runs shefrd or tmux.",
      "Stith needs a moment to notice a new session. Until then the card names the program and its folder.",
      "The first hover on a WSL tab can take a little longer, because Mullion has to ask WSL which session is running.",
    ],
    upstream:
      "Windows Terminal shows a tooltip with the tab's title. A picture of the tab on hover has been asked for since 2020 (#7093); Mullion has <a href=\"feature.html?id=tab-picture\">that too</a>, and this card adds the details.",
  },

  "move-to-shefrd": {
    problem:
      "A tab lives as long as its window. Moving a running agent into a session manager, where it survives the window, meant closing it, copying its session id and starting it again by hand, once for every tab.",
    how:
      "Mullion looks at what each tab runs and says what will become of it before anything moves. Then it makes the panes in shefrd, closes the tab, waits for its program to exit and starts the session again in its pane, so two copies never write to one conversation. If shefrd cannot make the panes, nothing is closed.",
    steps: [
      "Turn the shefrd integration on in Settings → Integrations.",
      "Right-click a tab, open <code>Move tab</code> and pick <code>To shefrd...</code> or <code>All tabs to shefrd...</code>",
      "Pick a space, or <em>New space</em>. With several tabs, choose one shefrd tab with a pane for each, or a tab each.",
      "Tick the tabs to move and press <code>Move</code>.",
    ],
    media: [
      { pending: true, base: "move-to-shefrd", caption: "Every tab in the window, with what happens to each. Agents continue where they were; shells reopen in the same folder." },
    ],
    notes: [
      "Scrollback is not moved. An agent shows its own history again when it resumes.",
      "A tab with an agent in the middle of a turn, or a program that would stop, starts unticked. A tab that already runs a session manager cannot be moved.",
      "The actions are <code>moveTabToShefrd</code> and <code>moveAllTabsToShefrd</code>, so you can give them keys.",
    ],
    upstream:
      "Windows Terminal has nothing like it. The nearest request is for tmux control mode (#3656), which would show tmux's own panes as tabs.",
  },

  "resource-use": {
    problem:
      "Task Manager says how much CPU a terminal uses right now, not whether that was for a tab that was printing or for nothing at all.",
    how:
      "Once a minute Mullion writes down the CPU time it used, split by thread, and how many bytes its tabs printed. A minute without output counts as quiet, so the page can show the cost of doing nothing beside the cost of doing something.",
    steps: [
      "Turn the activity log on in Settings → Activity.",
      "Leave Mullion open for a while.",
      "Open Settings → Activity → <code>Resource use</code> and compare <em>Tabs quiet</em> with <em>Tabs printing</em>.",
    ],
    media: [
      { base: "resource-use", caption: "CPU as a share of one core, for quiet minutes and for minutes when a tab was printing." },
    ],
    notes: [
      "It measures Mullion itself, not the programs in its tabs.",
      "Samples go to <code>resources.jsonl</code> beside <code>activity.jsonl</code>, and stop when the activity log is off.",
    ],
    upstream:
      "Windows Terminal has no view of its own resource use.",
  },

  "image-actions": {
    problem:
      "A terminal that draws pictures usually leaves them stuck there. A chart that is too small to read, or a screenshot you want to send on, meant finding the file it came from, if there was one.",
    how:
      "A click finds the image under the pointer and opens it over the window. It is the picture the program sent, not a shot of the screen, so enlarging it shows all of its detail. Text is read by the recognition built into Windows, on your own computer. An image you drag out is written to a temporary folder as a PNG first, and removed from there after a day. Programs that use the mouse themselves keep their clicks: hold Shift to reach the image instead.",
    steps: [
      "Show an image in a pane with a program that draws kitty graphics or Sixel.",
      "Click it to enlarge it, and use the mouse wheel to zoom. Esc closes it.",
      "Right-click it to copy it, copy the text in it, or save it.",
      "Drag it into a folder, a chat or an editor to drop it there as a PNG file.",
    ],
    settings: [
      { key: "image.clickToEnlarge", def: "true", note: "Click an image to enlarge it." },
      { key: "image.contextMenu", def: "true", note: "Right-click an image for its menu." },
      { key: "image.dragOut", def: "true", note: "Drag an image to another window." },
    ],
    media: [
      { base: "image-actions-enlarged", caption: "A chart opened over the window, with its size and what you can do with it underneath." },
      { base: "image-actions-menu", caption: "The menu of an image in the pane." },
    ],
    notes: [
      "Copying text needs a Windows language pack with text recognition.",
      "While text is selected, or with Ctrl or Alt held, a click goes to the terminal as before.",
    ],
    upstream:
      "Windows Terminal draws Sixel images but has no actions for them, and no request for any was found.",
  },

  "long-scrollback": {
    problem:
      "Windows Terminal kept at most 32,767 lines, whatever the setting said. One long build or a day of logs is more than that, and the start of it was gone.",
    how:
      "The higher limit is Windows Terminal's own work, taken before it reached a release. Memory is only used for lines that were written, and <code>cls</code> gives it back. Mullion adds what a history that long needs. There are only about 65,000 numbers for links, and they used to be given out again while old links still had them, so an old link could open the wrong address. Now a number in use is skipped, and when there are too many links the oldest turn into plain text. Cleaning up after links that scrolled away, and finding the marks for the scroll bar, no longer read the whole history each time.",
    steps: [
      "Open Settings, choose a profile, and go to Advanced.",
      "Set <code>History size</code>, for example to 1000000, and open a new tab with that profile.",
      "Print something long, such as <code>1..200000</code> in PowerShell, and scroll to the top.",
    ],
    settings: [
      { key: "historySize", def: "16384", note: "Set per profile. Every 100,000 lines take about 70 MB once they are filled, in a pane 120 columns wide." },
    ],
    media: [
      { base: "long-scrollback", caption: "History size, in a profile's Advanced settings. The question mark beside it says how much memory a long history takes." },
    ],
    notes: [
      "A pane that is already open keeps the history size it started with.",
      "With a million lines, resizing the window or searching can pause the pane for up to a second.",
      "Restoring a session brings back all of it. A history of more than 32,767 lines is saved compressed: a million lines of build output take about 14 MB on disk.",
    ],
    upstream:
      "Infinite scrollback was asked for in #1410 in 2019. Pull request #18290, merged in November 2026, raised the limit to about a billion lines, and #20889 made <code>cls</code> give memory back.",
  },

  "program-status": {
    problem:
      "With several agents or long jobs in tabs, the only way to know which one had stopped to ask you something was to click through them.",
    how:
      "Programs report their state with a short terminal sequence, the Program Status Protocol (OSC 7501). Mullion says it understands it, reads the reports and draws the state on the tab. It never guesses from silence: a program that reports nothing gets no mark. When a tab has several panes, it shows the one that needs you most.",
    steps: [
      "Run a program that reports its state, such as Claude Code, and switch to another tab.",
      "Watch its tab: a ring while it works, a question mark when it needs you.",
      "Hover the tab to read what it is waiting for.",
    ],
    settings: [
      { key: "showProgramStatus", def: "true", note: "Set per profile. When it is off, programs are told that Mullion doesn't support status reports." },
    ],
    media: [
      { base: "program-status", caption: "Four programs in the background: one working, one waiting for an answer, one done, one that failed." },
      { base: "program-status-setting", caption: "The switch is on a profile's Terminal Emulation page." },
    ],
    notes: [
      "The mark of a finished program goes away once you have looked at its pane.",
      "The number on the notification area icon needs that icon to be shown. Clicking the icon goes to a pane that is waiting.",
      "While the taskbar button shows a number, the number takes the place of the tab icon that <code>showTabIconOnTaskbar</code> puts there.",
    ],
    upstream:
      "Windows Terminal shows progress that a program reports, but not whether it is waiting for you. No request for this was found.",
  },

  "command-finished": {
    problem:
      "A build or a test run takes minutes, so you look at something else, and then find out much later that it had failed long ago.",
    how:
      "Shells can mark where a command starts and ends (shell integration, OSC 133). Mullion times the commands between those marks and tells you when one that ran long enough is over. The PowerShell prompt from Microsoft's shell integration guide marks only the prompt and the end, so there the time counts from when you press Enter.",
    steps: [
      "Set up shell integration for your shell, if it isn't already.",
      "Open Settings, choose a profile, and go to Advanced.",
      "Set <code>When a command finishes</code> to <em>Tell me unless I am looking at the pane</em>.",
      "Run something that takes longer than ten seconds and switch to another tab.",
    ],
    settings: [
      { key: "notifyOnCommandFinish", def: "never", note: "Set per profile: <code>never</code>, <code>unfocused</code> or <code>always</code>." },
      { key: "notifyOnCommandFinishAfter", def: "10", note: "Shorter commands, in seconds, stay quiet." },
      { key: "notifyOnCommandFinishAction", def: "all", note: "How to tell you: the bell on the tab, the taskbar, a desktop notification, or any mix." },
    ],
    media: [
      { base: "command-finished", caption: "The bell on the Build tab: its command ended while another tab was in front." },
      { base: "command-finished-setting", caption: "The setting on a profile's Advanced page. Open it to choose the seconds and how you are told." },
    ],
    notes: [
      "Without shell integration nothing happens, because Mullion can't tell where a command ends.",
      "Clicking the desktop notification goes to the pane.",
    ],
    upstream:
      "Asked for in #6372 in 2020, still open. No pull request for it was found.",
  },

  "link-over-rows": {
    problem:
      "A terminal joins the rows that it wrapped itself. Programs with boxes and indents, which coding agents are full of, wrap their own text, so the terminal sees separate rows and a long link stops at the edge of the box. Pointing at it said that the file was not there, and a click opened half an address.",
    how:
      "When a link reaches the edge of its box or of the window, Mullion looks at the next row. That row belongs to the link when it has the same sides and indent, when the whole word would not have fitted in one row, and when it does not begin like a sentence, another link or the next file of a list. This goes on for as many rows as the link takes. Every row of it is then the same link: they are underlined together, the card shows what the whole of it leads to, and a click, a copy and a link label use all of it. The sides of the box and the blank space stay out of it.",
    steps: [
      "Make a window narrow and ask a coding agent for a long web address or the full path of a file.",
      "Point at any row of it. All rows are underlined, and the card shows the whole link.",
    ],
    settings: [
      { key: "experimental.detectURLs", def: "true", note: "Finding addresses and paths in the output at all. Off, no rows are joined either." },
    ],
    media: [
      { base: "link-over-rows", caption: "An address that a program broke over two rows of its box. Both rows are underlined, and the line shows the page that the whole address leads to." },
      {
        kind: "evidence",
        caption: "What each row of that address leads to.",
        columns: ["Row pointed at", "Link"],
        before: { label: "The build before", rows: [["First row of the address", "https://learn.microsoft.com/en-us/windows/console/cons"], ["Second row of the address", "no link"]], mark: [0, 1] },
        after: { label: "Mullion", rows: [["First row of the address", "https://learn.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences"], ["Second row of the address", "https://learn.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences"]], mark: [] },
      },
    ],
    notes: [
      "It goes by how the text looks, so it can be wrong. In a test on 527 real texts wrapped at five widths, 99 of 100 joined links were right, and 2 of 100 broken ones were left as they were.",
      "A link that the program marks itself (OSC 8) is never changed.",
      "The rule is part of <a href=\"https://lintel.aylith.com\">Lintel</a>, so other terminals can use it.",
    ],
    upstream:
      "Asked for in #20921, closed as not planned: rows that a program wrote one by one are separate data to Windows Terminal. It does follow an address over rows that it wrapped itself.",
  },

  "paste-images": {
    problem:
      "A browser copies a picture and nothing else: no text, and no file. Ctrl+V then had nothing to type. Windows Terminal sends an empty paste in that case, and some programs take that as a hint to look at the clipboard, but Claude Code on Windows ignores it, so nothing happened.",
    how:
      "When the clipboard has a picture and neither text nor files, Mullion saves it as a PNG file in your temporary folder and pastes the path of that file. Coding agents take the path of a picture for the picture. The path is written the way the programs in the pane know it: <code>/mnt/c/…</code> in WSL, and likewise for Cygwin and MSYS2. Transparency is kept when the program you copied from offers it. Files older than a week are deleted the next time you paste a picture.",
    steps: [
      "In a browser, open the menu of a picture and choose <em>Copy image</em>.",
      "In Claude Code, press <code>Ctrl+V</code>. The picture is attached.",
    ],
    settings: [
      { key: "pasteImagesAsFiles", def: "true", note: "Save a copied picture and paste the path of the file. Off, only an empty paste is sent, as in Windows Terminal." },
    ],
    media: [
      {
        kind: "evidence",
        caption: "A picture copied in Chrome, pasted into Claude Code on Windows with Ctrl+V.",
        columns: ["What the terminal sends", "What Claude Code does"],
        before: { label: "Windows Terminal (upstream)", rows: [["An empty paste", "Nothing"]], mark: [0] },
        after: { label: "Mullion", rows: [["The path of the saved picture", "Attaches the picture"]], mark: [0] },
      },
    ],
    notes: [
      "The switch is <em>Paste a picture as a file</em> in Settings, Interaction, under paste behavior.",
      "Text wins. Copying cells from a spreadsheet offers both text and a picture, and the text is pasted.",
      "In an SSH tab the path is of a file on this PC, which the other computer can't read.",
    ],
    upstream:
      "Asked for in #19517, which is open. Windows Terminal sends an empty paste since #20037.",
  },

  "link-labels": {
    problem:
      "Opening a link meant reaching for the mouse. Mark mode can step from one link to the next, but on a screen full of links that is a lot of steps to reach the one you want.",
    how:
      "An action puts a short label on every link on screen, and typing a label acts on its link. The keys under your fingers come first, and the first letters go to the lowest links, because the newest output is at the bottom. When there are more links than letters, some labels get two, and no label is the beginning of another, so a link opens the moment its last letter is typed. Labels are read by key rather than by character, so they work in any keyboard layout. A link opened this way opens as a click would open it, with the same warning before a program file runs.",
    steps: [
      "In a pane, run <code>echo https://example.com/docs https://example.org/two</code>.",
      "Press <code>Ctrl+Shift+O</code>. A yellow letter appears at the start of each link.",
      "Type a letter to open its link, or press <code>Escape</code> to put the labels away.",
      "To copy a link or show its card instead, open Settings → Shortcuts, find the actions that label links and give them keys. They are in the command palette too.",
      "To use other letters, change <code>Letters for link labels</code> on Settings → Link Tooltip.",
    ],
    settings: [
      { key: "hyperlink.labelLetters", def: "\"fjdkslaghrueiwoqptyvbncmxz\"", note: "The letters to use, most convenient first. A to Z and 0 to 9; anything else and repeats are ignored, and with fewer than two usable letters the default is used." },
    ],
    media: [
      { base: "link-labels", caption: "Five links, five letters: web addresses, a link whose text is not its address, and a file path." },
    ],
    notes: [
      "The action is <code>labelLinks</code>, with <code>linkAction</code> set to <code>open</code>, <code>copy</code> or <code>showCard</code>. Only the first has a key by default.",
      "If you have already bound Ctrl+Shift+O to something else, your binding wins. Give <code>Terminal.LabelLinksToOpen</code> another key.",
      "Pressing the shortcut again while the labels are up puts them away.",
    ],
    upstream:
      "Windows Terminal can move between links in mark mode, which came with pull requests #13405 and #13494. Pull request #16929 offered letter labels for copying or jumping to any text that matches a pattern, and was closed in 2024 without being merged.",
  },

  "link-rules": {
    problem:
      "Every link got the same card. There was no way to say that a Jira key in a build log should be hoverable at all, that image links should show without waiting, or that one kind of link needs a button only your setup knows how to fill in. Upstream detects its own fixed set of URL patterns, plus whatever a program marks with OSC 8, and nothing else.",
    how:
      "Rules live in <code>hyperlink.tooltipRules</code> and are edited on Settings → Link Tooltip. A rule's match criteria — URI schemes, a pattern, a file-type group, extra extensions — are ANDed, and an unset criterion is skipped. A <em>Link</em> rule tests detected and OSC 8 links, its pattern searched anywhere in the link, case-insensitively; a <em>Text</em> rule's pattern is scanned over the output itself, case-sensitively, and whatever it finds becomes hoverable even though nothing marked it as a link (up to 16 text patterns are active at once). Both are ICU regular expressions with named groups — the engine the buffer scanner and the preview pipeline already used — because link rules compiled with <code>std::wregex</code> threw on every <code>(?&lt;name&gt;…)</code> and silently never matched. The first enabled rule that matches wins and nothing merges. With <code>hyperlink.manualRuleOrder</code> off the list is kept grouped by service and sorted by name, so what you see is the order that runs; rules the page cannot place go last, so a rule of your own never outranks a built-in one. Everything a rule changes is an override — show and hide delay, maximum width, the button list, pane versus tooltip, primary and alternative click action — and unticked means inherit. A custom button names an entry under <code>actions</code>; for <code>sendInput</code> and <code>wt</code> actions, <code>%u</code> in its argument is replaced with the hovered link. The editor opens with a Rule Preview card that takes a line of sample text and shows what the rule actually finds in it: the matched run highlighted where it sits, the named captures (<code>key = ACME-8209</code>), and whether the pattern compiles at all.",
    steps: [
      "Open Settings → Link Tooltip. Under <code>Rules</code>, open the <code>Add rule</code> menu and pick <em>Jira: Issue keys in output, like ACME-8209</em>. Presets already in your list are greyed out.",
      "Open the new rule. The Rule Preview card starts with the preset's own example, <code>Deployed ACME-8209 to staging</code>, with <code>ACME-8209</code> highlighted and <code>key = ACME-8209</code> under it. Edit the line and watch the match follow.",
      "Turn on <code>Show which rule matched</code> in the Defaults half of the page.",
      "In a pane, run <code>echo 'Deployed ACME-8209 to staging'</code> and hover the key. It is hoverable, and the card's far edge says <em>Matched by</em> and the rule's name. Click the name and Settings opens on that rule.",
      "Hover an ordinary URL. The same line says <em>No rule matched</em> — the answer to \"why is this link not previewed the way I set it up\".",
      "Back in the rule, open <code>Overrides</code>, tick <code>Show delay</code> and set it to 0. Only links this rule matches now show their card at once.",
      "Add a <em>Link</em> rule with <code>md</code> under extensions. Under <code>Built-in buttons</code>, tick <code>Override the default buttons for this rule</code> and leave only <code>Copy link</code> checked. Hover the path of a Markdown file: the card shows Copy link and a <code>⋯</code> button, and the ⋯ menu holds Open, Show in Explorer and Show in pane.",
    ],
    settings: [
      { key: "hyperlink.tooltipRules", def: "[]", note: "The rules, in precedence order. Per rule: <code>match</code> (<code>link</code> or <code>text</code>), <code>schemes</code>, <code>pattern</code>, <code>fileTypeGroup</code>, <code>extensions</code>, <code>showDelay</code>, <code>hideDelay</code>, <code>maxWidth</code>, <code>buttons</code>, <code>showInPane</code>, <code>primaryAction</code>, <code>alternativeAction</code>, <code>actions</code>, <code>integration</code>, <code>preview</code>." },
      { key: "hyperlink.manualRuleOrder", def: "false", note: "Off, rules are grouped by service and sorted by name. On, they become one flat list you drag into order." },
      { key: "hyperlink.tooltipShowRule", def: "false", note: "Name the rule the card came from, or say that none matched. The name opens that rule in Settings." },
    ],
    media: [
      { base: "link-rules-editor", caption: "A rule open in the editor. The Rule Preview card shows what the pattern finds in a line of output, and the named capture it reads back." },
      { base: "link-rules-matched", caption: "With Show which rule matched on, the card names the rule that produced it." },
      { base: "link-rules-more", caption: "A rule that keeps only Copy link on Markdown files: the buttons it left off are in the ⋯ menu." },
    ],
    notes: [
      "The automatic group order is GitHub, Unblocked Code, Jira, Slack, Stith, shefrd, git, files, then anything else. Unblocked sits above Jira on purpose: a specific <code>UNB-123</code> task id has to be tried before Jira's broad <code>PROJECT-number</code> pattern would claim it.",
      "A preset is a starting point written into your rule, not a live link. A preset counts as already added if a rule carries its name, even after its pattern has been edited by hand — the dedup asks \"is this preset in my list\", not \"is this regex\".",
      "Opening a rule used to write its displayed default delays and width back into it, ticking the overrides on by themselves. The setters now refuse a write while the override is off; rules created before that may carry values that arrived that way.",
      "Unticking a built-in button tidies the card without taking the action away: whatever is off and could act on the hovered link goes in a <code>⋯</code> menu at the end of the row, and the row is just the ⋯ when every button is off. A button that cannot act on the link is left out of both, such as Copy path on a URL. With <code>hyperlink.tooltipActions</code> off there are no buttons and no menu.",
      "For a path, <em>Copy link</em> copies it as it is written in the terminal, a POSIX path included, and <em>Copy path</em> copies the Windows path it opens, such as <code>\\\\wsl.localhost\\Ubuntu\\home\\…</code>. Neither copies a <code>file://</code> URI. When the two would copy the same text, as for <code>C:\\src</code>, the card shows one button for both: Copy link when Copy path is not in the button list, Copy path otherwise.",
    ],
    upstream:
      "Configurable patterns for turning text into links, with custom handlers, is microsoft/terminal#8849, open since January 2021. A maintainer's spec draft that covered it (#15700, \"Triggers and Custom Clickable Links\") was closed without landing.",
  },

  "click-chords": {
    problem:
      "Upstream has one gesture: Ctrl+click opens. You cannot make a middle click copy a link, keep clicks from launching anything while still getting the card, or make one class of link unfollowable. And turning off <code>experimental.detectURLs</code> to stop the URL guessing also emptied the pattern set that text rules and integrations are scanned from, so a switch meant to silence false positives disabled rules written on purpose.",
    how:
      "<code>experimental.detectURLs</code> now governs only the two built-in URL patterns; rule and integration patterns keep matching with it off. <code>hyperlink.clickable</code> decides whether a click acts at all — off, links are still detected, highlighted and previewed, and the card's buttons are how you act on one — and <code>hyperlink.clickableKinds</code> chooses which of automatically detected URLs, rule matches and OSC 8 links a click reaches. Each of the two chords is a modifier, matched exactly so a Ctrl chord does not fire while Ctrl+Shift is held, plus a gesture. A left-click chord acts on release and only if the click did not become a selection, so dragging across a URL still selects it; middle and double act on press. Alt and Shift also start block and extended selections: on a link the chord wins, everywhere else selection is untouched. A chord runs an action id — one of the card's button ids, <code>none</code>, or an entry under <code>actions</code> — through the same function the card's buttons go through, so a chord bound to <code>copyLink</code> does exactly what the Copy link button does. Before this, a click reached the shell down a different path from the Open button, and a rule's actions were never consulted on click at all. A rule can swap either action for its own; the chords themselves stay global.",
    steps: [
      "Open Settings → Link Tooltip and expand <code>Make links clickable</code>.",
      "Set <code>Alternative action</code> to <code>No modifier</code>, <code>Middle click</code>, <code>Copy link</code>.",
      "In a pane, run <code>echo https://github.com/microsoft/terminal</code>. Middle-click the URL: it is on the clipboard and nothing opens. A plain left click still opens it, and dragging across it still selects.",
      "Under <code>Which links respond to a click</code>, clear <code>Matches from your rules</code>. A rule's text match is still highlighted and still gets its card, but clicking it does nothing.",
      "To make one kind of link unfollowable without turning clicking off everywhere, open that rule and set its <code>Primary action</code> to <code>Do nothing</code>.",
    ],
    settings: [
      { key: "experimental.detectURLs", def: "true", note: "The built-in URL patterns only. Rules and integration patterns match either way." },
      { key: "hyperlink.clickable", def: "true", note: "Off, links are still highlighted and still get the card; you act through its buttons." },
      { key: "hyperlink.clickableKinds", def: "[\"detected\", \"rules\", \"osc8\"]", note: "Which kinds of link a click reaches." },
      { key: "hyperlink.primaryClickModifier", def: "\"none\"", note: "<code>none</code>, <code>ctrl</code>, <code>alt</code>, <code>shift</code>, <code>win</code>, <code>ctrlAlt</code>, <code>ctrlShift</code>, <code>altShift</code> or <code>ctrlAltShift</code>." },
      { key: "hyperlink.primaryClickGesture", def: "\"left\"", note: "<code>left</code>, <code>middle</code> or <code>double</code>. Right click is not offered: it belongs to the context menu and paste." },
      { key: "hyperlink.primaryAction", def: "\"open\"", note: "<code>open</code>, <code>copyLink</code>, <code>copyPath</code>, <code>reveal</code>, <code>showInPane</code>, <code>none</code>, or an id under <code>actions</code>." },
      { key: "hyperlink.alternativeClickModifier", def: "\"ctrl\"", note: "So Ctrl+click still opens, as it does upstream." },
      { key: "hyperlink.alternativeClickGesture", def: "\"left\"", note: "As above." },
      { key: "hyperlink.alternativeAction", def: "\"open\"", note: "As above." },
      { key: "safeUriSchemes", def: "[\"stith\"]", note: "Schemes that open without the unsafe-URI confirmation. Upstream's default is empty. Setting your own list replaces this one; an empty list confirms them all." },
    ],
    media: [
      { kind: "compare", before: "click-chords-settings-upstream", after: "click-chords-settings", caption: "Make links clickable, expanded: which links a click reaches, and the two chords, each a modifier, a gesture and an action." },
    ],
    notes: [
      "The pickers in Settings offer <em>Do nothing</em> and the built-in buttons. An id under <code>actions</code> is written in settings.json; once it is there the picker shows it rather than appearing blank.",
      "This replaces the earlier fork-only single-click switch, so plain click and Ctrl+click both open out of the box.",
    ],
    upstream:
      "Configuring what a link click does is microsoft/terminal#13598, still open, and folded by the maintainers into the broader mouse-bindings request #1553, also open. Neither has a PR.",
  },

  "integration-previews": {
    problem:
      "A link in terminal output is a URL and nothing more. To find out whether the pull request a build printed has merged, or what <code>ACME-8209</code> is about, you open a browser, wait, read and come back — for every link, every time. A bare identifier is worse: an issue key in a commit message is not a link at all.",
    how:
      "Each integration is an <code>integration.json</code> manifest: matchers that claim a link or a run of text (ICU patterns whose named groups become template variables), the settings and credentials it needs, fetch steps — HTTP, or a local command whose output is JSON — chained through <code>{{step:/json/pointer}}</code> templates, and the fields, field groups, tabs and actions the card draws. GitHub, Jira, Slack, Stith, shefrd and Unblocked Code ship built in, and a manifest under <code>%LOCALAPPDATA%\\Microsoft\\Windows Terminal\\Integrations</code> with the same id replaces a built-in. The card shows a loading state, then the fields; an integration missing a required setting says <em>not configured</em> and contacts nothing, and a failed fetch shows its error inline without taking the card down. A result is cached per match for the manifest's <code>cacheSeconds</code> — 300 for GitHub, Jira and Slack, 30 for Stith — and no tab is built until it is opened; Jira's comments are not even requested until then. Markdown and Jira's ADF render as formatted text, tables and code blocks included. Credentials live in the Windows credential vault under <code>WindowsTerminal/Integrations/&lt;id&gt;</code>, and a link matcher can require the hovered host to equal a configured setting, so a look-alike link never starts a fetch and never sees a token. GitHub runs <code>gh auth token</code> first and only falls back to a stored token, so a signed-in CLI needs no setup. A card can also act: Jira's offers the issue's transitions, choosing one changes the status badge in place, and Undo appears only when the workflow has a way back.",
    steps: [
      "Open Settings → Integrations and open <code>GitHub</code>. With the GitHub CLI signed in there is nothing to fill in; the page shows which account it connected as, with a <code>Refresh</code> button.",
      "In a pane, run <code>echo https://github.com/microsoft/terminal/issues/8849</code> and hover the link. One line shows the issue's title and state. Press the arrow at its start for the description and the details. Comments are a switch away, under <code>Tabs</code> on GitHub's page.",
      "Open <code>Jira</code> on the Integrations page and fill in <code>Site host</code>, <code>Account email</code> and <code>API token</code> (id.atlassian.com → Security → API tokens). Until all three are set it says <em>Not configured</em> and is never contacted.",
      "Under <code>Detect in output</code>, press <code>Add as rule</code> beside the issue-key pattern. Print a key from your site and hover it: the ticket's summary, status, type and assignee, with its parent in a breadcrumb above the title.",
      "Press the status on the card and choose another. The badge changes without a second hover, and <code>Undo</code> puts it back.",
      "Back on the integration's page, clear boxes under <code>Fields in Details</code> to trim the card's Details tab, or add rows of fields under the title. Only what you changed is stored.",
    ],
    settings: [
      { key: "integrations", def: "{}", note: "Per integration id: <code>enabled</code>, <code>settings</code>, <code>rows</code> with the fields under the title, and <code>fields</code> / <code>tabs</code> as overrides — a key not mentioned takes the manifest's default. Never credentials." },
    ],
    media: [
      { kind: "compare", before: "one-line-card-issue-upstream", after: "one-line-card-issue", caption: "Hovering a GitHub issue link: upstream's tooltip is the bare URL; Mullion's card shows the issue’s state, title and number, and opens into its description and details." },
      { base: "integration-previews-message", caption: "A chat message opened as the full card, with the replies under it." },
      { base: "integration-previews-settings", caption: "Part of the page for Jira: credentials kept in Windows Credential Manager, never in settings.json, and the fields of its card, on a sample ticket." },
    ],
    notes: [
      "Field choices are stored as overrides, not as the list of fields to show. A list could not tell \"I turned that off\" from \"that did not exist when I chose\", so every field a manifest gained later stayed hidden from anyone who had ever ticked a box. The older list form is still read.",
      "The credential vault is per Windows user, so every Terminal built from this repo sees the same stored credentials. That is deliberate.",
      "A bare <code>repo#number</code> names no owner. GitHub tries owners you picked before, then pinned organizations, then every owner your account can reach, then repository search; with <code>Assume the most-starred repository</code> on (the default) the card says which owner it assumed and lets you change it.",
    ],
  },

  "integration-pages": {
    media: [
      { kind: "compare", pending: true, before: "integration-pages-card-upstream", after: "integration-pages-card", caption: "Hovering a Stith session link: a bare URL tooltip upstream; Stith's own session page inside the card in Mullion, on its Page tab." },
    ],
    problem:
      "Some services already have a better view of a thing than any card could rebuild. Stith's session view has tabs, grouped sections and live state; the card had a dozen flat fields, and the real page meant leaving the terminal for a browser.",
    how:
      "A manifest's <code>embed</code> key is a URL template, expanded with the same values as a matcher's link; Stith's is <code>{{settings.baseUrl}}/embed/s/{{id}}?host=mullion</code>, its chromeless session view. When it is set, the full card and the preview pane have a <em>Page</em> tab, and the page is loaded with <code>theme=dark</code> or <code>theme=light</code> appended to match the app. It is hosted by a WebView2 composition controller whose visual is a child of a XAML element, so it clips, scrolls and layers with the card; the first version parented a WebView2 window to the Terminal's top-level window, where the page loaded and was never drawn. Navigation within the page's origin is allowed, so its own tabs work; any other origin, and anything that asks for a new window, is cancelled and opened through the terminal's normal link handling. A certificate error is accepted only for the page's own origin. In the card the page grows the card to the pane and keeps it up while you read; <em>Esc</em>, a click on the terminal, another tab of the card, a pane resize or switching tabs puts it away. In the pane the page takes the place of the text, and stays chosen, so each link shown there opens on its page.",
    steps: [
      "Open Settings → Integrations → <code>Stith</code> and check <code>Server</code> points at a running stith dashboard (it defaults to <code>https://stith.lvh.me</code>).",
      "In a pane, print a session link — <code>echo stith://session/&lt;id&gt;</code> with a real session id — and hover it. A bare <code>stith://</code> link is hoverable without OSC 8.",
      "Open the full card with the arrow at its start and press its <code>Page</code> tab. The card grows and shows the session's own page, tabs and all, and stays open while the pointer is inside it.",
      "Press <em>Esc</em> to put it away. Then press <code>Show in pane</code>, and in the pane press <code>Page</code>: every session link shown there now opens straight onto its page.",
    ],
    notes: [
      "Of the built-in integrations only Stith declares a page. A user manifest adds one with a single <code>embed</code> key.",
      "It needs the WebView2 runtime, which Windows 11 includes. The older <code>html</code> manifest key, an inline document rendered in place of the fields, still uses the window-hosted approach and so still does not show.",
    ],
  },

  "file-previews": {
    problem:
      "A path in output was something to click and hand to whatever app Windows associates with the extension. Checking what a log, a config file, a screenshot or a generated report actually contains meant leaving the terminal to open it, even when one glance would have answered the question.",
    how:
      "A file link previews by itself, independent of the rules, and leaves the card's <em>No rule matched</em> line alone. The top line has the file's icon, its size and its age. Text is decoded as UTF-8 or BOM-marked UTF-16; source files get syntax colours, and Markdown has <em>Formatted</em> and <em>Raw</em> buttons, with YAML frontmatter shown as metadata. PNG, JPEG, GIF, BMP and TIFF show their first frame, PDFs render through Windows' own PDF API, and DOCX, XLSX and PPTX are unpacked and read in-process — paragraphs and tables, cells with their cached formula values, slide text — with no Office, no macros, no recalculation and no external relationships followed. The card shows up to 200 lines; <em>Show in pane</em> adds selectable text with line numbers, zoom for images and PDF pages with <em>Fit</em>, 50%, 100% and 200%, a PDF page picker, and a sheet or slide selector. Limits are labelled when they are hit: 50 MiB of input, 1 MiB of extracted text, 32 MiB of Office XML, 16 megapixels per image, 200 rows by 50 columns per sheet, 10,000 PDF pages. Legacy Office formats and other binaries show the type and size with an explanation instead. Each hover and each pane Refresh rereads the file; nothing is cached on disk.",
    steps: [
      "In a PowerShell pane, run <code>echo C:\\Windows\\System32\\drivers\\etc\\hosts</code> and hover the path. The card shows the file's first lines, its type and its size.",
      "Print the path of a Markdown file and hover it. Switch between <code>Formatted</code> and <code>Raw text</code>.",
      "Hover the path of a PDF or an image and press <code>Show in pane</code>. Use <code>Fit</code> and the zoom buttons, and the page picker for a PDF.",
      "In a WSL pane, run <code>realpath ~/.bashrc</code> and hover the result. The file inside the distro previews the same way.",
      "Hover a folder's path, such as <code>C:\\Windows\\Web</code>. The card counts the folders and files in it and lists them, folders first.",
      "In an Ubuntu pane, run <code>echo /etc/os-release</code> and hover it. It is a symlink to <code>/usr/lib/os-release</code>: the card previews that file, and its arrow line names it.",
    ],
    media: [
      { kind: "compare", aligned: true, before: "file-previews-markdown-upstream", after: "file-previews-card", caption: "A Markdown file's path under the pointer: upstream does not detect the path, so nothing appears; Mullion renders the file, with its frontmatter as metadata and tabs for the formatted and the raw text." },
      { base: "file-previews-folder", caption: "A folder's path: the card has a folder icon, says how many folders and files are in it, and lists them, folders first." },
      { base: "file-previews-pane", caption: "A PDF in the pane, with its pages in a list, Fit and three sizes." },
    ],
    notes: [
      "Paths on other computers aren’t opened or previewed from printed text, and neither is a path here that leads there through a link. The card says so and copies the path. Markdown previews load no pictures from the web.",
      "A link previews what it points to. Windows follows its own symbolic links and junctions. It cannot follow a Linux symlink seen through <code>\\\\wsl.localhost</code>, or a path that passes through one, such as <code>/lib/os-release</code> where <code>/lib</code> links to <code>usr/lib</code>. For those the distribution is asked once, with <code>readlink -f</code>, and only after Windows has failed on a path that has a link in it. A link into <code>/mnt/c</code> previews the Windows file. A link to nothing says so: <em>This link points to /nowhere, which does not exist.</em>",
      "A rule's own preview switches still apply: a rule with <code>Show preview</code> off, or naming an integration, decides for the files it matches.",
      "A bare POSIX path printed in a non-WSL pane is looked for in each registered distribution, off the UI thread, and accepted only when exactly one has it. Otherwise the card says it was not found, or that it exists in several and the path should name the distribution.",
      "The presets menu has Text files, PDF files and Office documents rules for when a file type should behave differently from the defaults.",
    ],
  },

  "preview-pane": {
    problem:
      "A card over the terminal is the wrong place for a long description or a comment thread: it is small, it goes when the pointer leaves, and reading three links in a row means three cards opening and closing over your output. The first version of the pane had room, but a look of its own: a large logo, the address three times, and its switches loose at the bottom.",
    how:
      "<em>Show in pane</em> opens a pane with the same card the link has over the terminal: status, tabs, fields and buttons are in the same places and do the same, only as large as the pane. The title and the buttons stay in view and only the text scrolls, and in a wide pane the lines stop at a width that is easy to read. In a narrow one a ticket keeps its number, and other parts make way. The groups under <em>Details</em> stand side by side only while no value in them has to wrap. A second link takes the place of the first in the same pane. Three buttons at the end of the title belong to the pane. <em>Follow the links you point at</em> shows each link the pointer rests on, and no cards open in that tab until you turn it off or close the pane. <em>Keep this link</em> lets another link show only while you point at it; then the kept one is back, on the tab it was on. Choosing <em>Show in pane</em> lets go of a kept link. <em>Close pane</em> is the X in the corner. Links inside the text have previews of their own, to at most four levels.",
    steps: [
      "Point at a link that has a preview, such as <code>echo https://github.com/microsoft/terminal/issues/8849</code>, and press <code>Show in pane</code>.",
      "Press the arrow at the end of the title, <code>Follow the links you point at</code>. Move the pointer over other links: the pane shows each one, and no cards open.",
      "Press the pin, <code>Keep this link</code>, point at another link, then move away. The kept one comes back.",
      "Point at a link inside the text in the pane: it gets a card of its own. To get the same inside the cards over the terminal, turn on <code>Cards for links inside a card</code> on the Link Tooltip page.",
      "Press <code>F5</code> in the pane to ask again, or to read a file again. <code>Refresh</code> is also under <code>…</code>.",
    ],
    settings: [
      { key: "hyperlink.previewInPane", def: "false", note: "Send a hovered link's details to a pane instead of a card. A rule can override it with <code>showInPane</code>." },
      { key: "hyperlink.tooltipNested", def: "false", note: "Preview links found inside a card's own content, each in a card of its own. In the pane they always are. With the keyboard, Space on such a link opens its card and Esc goes back." },
    ],
    media: [
      { kind: "compare", before: "one-line-card-issue-upstream", after: "preview-pane-issue", caption: "The same link. Upstream has a tooltip with the address; Mullion opens the issue in a pane beside the output, with room to read it." },
      { base: "preview-pane-follow", caption: "Following: the pane shows the pull request under the pointer, and says that no cards open meanwhile." },
      { base: "preview-pane-comments", caption: "A ticket in the pane, with its comments." },
      { base: "preview-pane-narrow", caption: "The same ticket in a narrow pane. Its number stays, and the buttons still fit." },
      { base: "preview-pane-details", caption: "A pull request’s Details. The two groups go one under the other before a branch name has to wrap." },
    ],
    notes: [
      "A pane that comes back with its window starts empty, and says how to fill it.",
      "A service's own page is a tab in the pane. It stays open for the next link that has one.",
    ],
  },

  "path-smarts": {
    problem:
      "Four ways a correct path came out wrong. A bare POSIX path — how most tools print one — went through a URI parser that throws for anything without a scheme, so the card said <em>Invalid URI</em> for a real, openable file. <code>~/.claude/plans/x.md</code> was detected from its first slash, as <code>/.claude/plans/x.md</code>, which does not exist. A path ending a sentence, <code>…/x.md.</code>, was classified by the extension <code>.md.</code> and previewed as a generic file. And dragging <code>Z:\\home\\me\\a.png</code> from a drive mapped to <code>\\\\wsl.localhost\\Ubuntu</code> onto a WSL pane pasted <code>/mnt/z/home/me/a.png</code>.",
    how:
      "A bare absolute POSIX path skips URI parsing and goes through the same resolution as a <code>file://</code> link, so its <code>\\\\wsl.localhost\\&lt;distro&gt;\\…</code> form comes from one place. The detection pattern keeps a leading <code>~</code>, and <code>~/</code> resolves to the source distribution's home, or to the Windows profile directory in a pane that is not WSL; with no known home there is no candidate, never a guess. A WSL home is the distribution's default user looked up in its <code>/etc/passwd</code> over <code>\\\\wsl.localhost</code>, with no shell started, cached per distribution and warmed off the UI thread when a WSL pane's settings apply. A detected path never ends on <code>.</code>, <code>:</code>, <code>!</code> or <code>?</code>; inside a path they still match. For a file dropped onto a profile whose <code>pathTranslationStyle</code> is <code>wsl</code>, the drive letter is looked up with <code>WNetGetConnectionW</code> first, and one mapped to <code>\\\\wsl.localhost\\&lt;distro&gt;</code> or <code>\\\\wsl$\\&lt;distro&gt;</code> becomes the distro's own path. Every other drive, other network drives included, still becomes <code>/mnt/&lt;letter&gt;</code>.",
    steps: [
      "In a WSL pane, run <code>echo /etc/hosts</code> and hover it. The card shows the <code>\\\\wsl.localhost\\&lt;distro&gt;\\etc\\hosts</code> path it will open, and a click opens it.",
      "Run <code>echo 'Read ~/.bashrc.'</code> and hover the path. It resolves to <code>.bashrc</code> in your home in that distro, and the full stop is not part of it.",
      "Map a drive to the distro (Explorer → This PC → Map network drive, folder <code>\\\\wsl.localhost\\Ubuntu</code>, say as <code>Z:</code>).",
      "Drag a file from <code>Z:\\etc</code> onto the WSL pane. It pastes as <code>/etc/…</code>, not <code>/mnt/z/etc/…</code>.",
    ],
    settings: [
      { key: "profiles.list[].pathTranslationStyle", def: "\"none\"", note: "How dropped paths are rewritten: <code>none</code>, <code>wsl</code>, <code>cygwin</code>, <code>msys2</code> or <code>mingw</code>. Generated WSL profiles get <code>wsl</code>." },
    ],
    media: [
      { kind: "compare", aligned: true, before: "path-smarts-tilde-upstream", after: "path-smarts-tilde", caption: "A <code>~/</code> path at the end of a sentence in a WSL pane: upstream does not detect it; Mullion resolves it to the distro user’s home, leaves the full stop out, and previews the file." },
    ],
    notes: [
      "A <code>~/</code> path hovered before that distribution's home is cached shows nothing yet rather than a guessed path. Opening the link, and the card's buttons, look the home up on a background thread, so they work even then.",
    ],
    upstream:
      "Translating dropped paths for WSL is upstream's (microsoft/terminal#11625); the mapped-drive case is not in any upstream issue. Clickable file paths in general are requested in #2671, still open.",
  },

  "tab-edges": {
    problem:
      "In a horizontal strip every tab gets a slice of the window's width. Once there are more than a handful, a tab named after what it is running — a branch, a host, a dev server — is down to an icon and three letters. There was nowhere else to put the tabs.",
    how:
      "<code>tabPosition</code> is a window setting with four values. Top is the shipped layout and the only one that draws the tabs into the title bar. The other three leave the window frame alone and put the strip in the page body; the title bar then shows the active tab's title instead, and for left and right it also takes the elevation shield and workspace button, which would otherwise stack at the top of a 200 px column (both only while <code>showTabsInTitlebar</code> is on). A left or right strip is a column of its own, 200 px wide to start, and the splitter on its inner edge drags it between 100 and 400 px. MUX's TabView keeps its stock template. An earlier version swapped in a rotated copy, and that emptied the strip every time the orientation changed: the tabs are live elements, and they never arrive in the new list a fresh template builds. So now the items panel the list has already built is turned vertical, and the strip's footer moves into a sidebar grid so it doesn't take the column's width. Drag-to-reorder, tear-out, keyboard cycling and the automation tree all keep working. The layout is reset and re-applied on every settings reload, which is how the dropdown and the <code>toggleVerticalTabs</code> action move the strip in a running window. <code>tabWidthMode</code> can't follow into a column, because Equal and Compact divide the strip's width inside compiled MUX code, so a vertical strip is pinned to size-to-content and that dropdown is greyed out.",
    steps: [
      "Open Settings → Personalization, expand <code>Tab strip</code> under Tabs and layout, and set <code>Tab position</code> to Left. The window reflows as soon as you save.",
      "Open a few tabs. They stack down the left edge, and the title bar shows the active tab's title.",
      "Drag the column's right-hand edge to widen or narrow it.",
      "Set <code>New tab button position</code> to <code>Under the last tab</code> to keep the + right under the tabs instead of at the foot of the column. It is greyed out for Top and Bottom, where the button always sits beside the tabs.",
      "To flip between Top and Left without opening Settings, run <code>Toggle vertical tabs</code> from the command palette, or bind it to a key under Actions.",
    ],
    settings: [
      { key: "tabPosition", def: "\"top\"", note: "top, bottom, left or right. Only top draws the tabs into the title bar." },
      { key: "newTabButtonPosition", def: "\"bottom\"", note: "bottom or afterTabs. Read only for a left or right strip." },
      { key: "tabWidthMode", def: "\"equal\"", note: "Upstream's. Ignored, and greyed out in Settings, while the strip is vertical." },
    ],
    media: [
      { kind: "compare", before: "tab-edges-left-upstream", after: "tab-edges-left", caption: "The strip on the left: six tabs named after what they run, every title readable in full, and the active tab’s title up in the title bar." },
      {
        kind: "evidence",
        caption: "What a screen reader can reach after the strip moves in an open window. Before the fix, the text of the pane was gone after the first move, and the tabs too after the second; now everything is still there.",
        source: "every element of the window, read with UI Automation after each change of tabPosition",
        columns: ["Tab position", "Elements", "Tabs", "Pane"],
        before: { label: "Mullion before the fix (commit f7cf7f55a)", rows: [["Started at the left","28","3 of 3","found"],["Top, while it runs","20","3 of 3","not found"],["Back to Left, while it runs","3","none","not found"]], mark: [1, 2] },
        after: { label: "Mullion with the fix (commit fbcc09859)", rows: [["Started at the left","28","3 of 3","found"],["Top, while it runs","27","3 of 3","found"],["Back to Left, while it runs","28","3 of 3","found"]], mark: [1, 2] },
        note: "Three tabs, one pane each. Upstream has no such setting. No input was sent.",
      },
      { base: "tab-edges-settings", caption: "The Tab strip group under Personalization. With the tabs on the left, Tab width mode is greyed out, because a column has no width to divide." },
    ],
    notes: [
      "The sidebar width is not saved. Every new window starts at 200 px.",
      "The strip and its drag handle have the colors of Mullion's own theme, also when Windows is set to the other one.",
      "<code>toggleVerticalTabs</code> has no default key and only changes the in-memory setting, like <code>toggleAlwaysOnTop</code>. The next settings reload puts back whatever settings.json says, so use the Settings UI to make a position stick.",
      "This is a window setting, not a theme one, even though it sits beside <code>useMica</code> and <code>frame</code> in spirit. Built-in themes are never written back to settings.json, so a value the Settings UI stored on one would work for the session and then disappear on the next reload.",
    ],
    upstream:
      "Requested as microsoft/terminal#835, open since May 2019. Upstream has a hack-week prototype, and #20240, a spec-only PR closed without a merge in December 2026, puts the setting on <code>theme.window.tabPosition</code> and re-templates the TabView for left and right. Mullion follows the prototype's grid layout but differs on both of those points: the setting is a window setting, for the reason above, and the template is never replaced, which is what lets a running window change position without losing its tabs.",
  },

  "window-dock": {
    problem:
      "A terminal you keep against one side of the screen has to be put back by hand every time something moves it. Windows Terminal already had exactly this behaviour, but only as quake mode: always the top edge, always half the height, and only for the summoned window.",
    how:
      "Quake mode was already a dock: the top edge at 50% of the monitor's work area, moving refused, resizing allowed only from the bottom, all done by a few checks in the window layer. <code>dockWindow</code> and <code>dockSize</code> generalise those checks. The arithmetic is the same, with the edge and percentage taken from settings. Moving is refused (Alt+Space → Move included), and only the edge facing away from the dock can be dragged. A docked window that lands on another monitor (Win+Shift+Arrow) re-snaps to the same edge there. Left, right and bottom docks are sized against the work area plus the invisible resize border only, so they stop at the taskbar instead of standing a title bar's height on top of it. Quake mode still wins: a summoned quake window goes to the top at half height whatever these settings say, because summoning is a different gesture from docking. <code>dockSize</code> is clamped to 10–90%. Below that the window is barely there, and above it docking is an awkward way to say maximized. Changes apply to the open window on save.",
    steps: [
      "Open Settings → Personalization and, under Window behaviour, set <code>Dock the window</code> to Left.",
      "Expand it and set <code>Docked size</code>, a percentage of the screen between 10 and 90. Save, and the window snaps to the edge.",
      "Try dragging it by the title bar: it stays where it is. Drag its right edge: that one resizes.",
      "Set it back to Off for an ordinary window.",
    ],
    settings: [
      { key: "dockWindow", def: "\"off\"", note: "off, top, bottom, left or right." },
      { key: "dockSize", def: "50", note: "Percent of the monitor's work area the docked window covers, clamped to 10–90." },
    ],
    media: [
      { base: "window-dock-left", caption: "Docked to the left edge at 35% of the screen. The window runs full height and stops at the taskbar." },
      { base: "window-dock-settings", caption: "Dock the window, under Personalization, with the size slider inside it." },
    ],
    notes: [
      "Dragging the inner edge resizes the window, but it doesn't change <code>dockSize</code>. The setting is still the size the window docks at.",
    ],
    upstream:
      "No upstream issue asks for docking to any edge. The closest is microsoft/terminal#11162 (open), which asks for a quake window taller than half the screen. This doesn't give you one: quake mode deliberately keeps its own top-edge, half-height placement.",
  },

  "focus-bell-tab": {
    problem:
      "A program can ring the terminal's bell to say it has finished, and a tab that rings in the background shows a bell beside its title. With several agents or builds running in their own tabs, the only way to find the ones that rang was to scan the tab strip for the glyph and click each one.",
    how:
      "<code>focusBellTab</code> looks at the tabs to the right of the current one, wrapping round to the start, and selects the first whose bell is showing. Selecting a tab clears its bell, as it always has, so pressing it again moves on to the next ringing tab, and once none is left it does nothing: no wraparound to the current tab, no sound, no message. It is in the command palette as <em>Focus next tab with a bell</em> and ships unbound.",
    steps: [
      "Bind it in Settings, Actions, or add <code>{ \"command\": \"focusBellTab\", \"keys\": \"ctrl+alt+b\" }</code> to settings.json.",
      "In a background tab, run <code>sleep 5; printf '\\a'</code> (bash) and switch away. The tab shows a bell when it rings.",
      "Press the key. The ringing tab is selected and its bell clears.",
    ],
    media: [
      { kind: "compare", before: "focus-bell-tab-upstream", after: "focus-bell-tab", caption: "Two background tabs have rung their bell. Searching the command palette for <em>bell</em>: upstream has no such command; Mullion offers <em>Focus next tab with a bell</em>." },
    ],
    notes: [
      "The profile's <code>bellStyle</code> must not be <code>none</code>, or the bell never reaches the tab and there is nothing to jump to.",
    ],
    upstream:
      "Asked in #19788. The one pull request, #19789, added the same action under the same name and was closed so the design could be settled in the issue first. The maintainers' sketch there is a <code>filter</code> argument on <code>nextTab</code> (bell, activity, progress states); this keeps to the issue's own proposal, a separate action, so whatever upstream lands can sit beside it. Selecting the most recently ringing tab when a hidden window is summoned (#20531, closed as a duplicate) is not covered.",
  },

  "equalize-panes": {
    problem:
      "A new pane always splits the pane that has focus in two. Split a tab right twice and the columns come out as a half and two quarters; build a grid and the rows and columns are all different sizes. Evening them out meant pressing the resize keys until they looked about right.",
    how:
      "<code>equalizePanes</code> moves every separator in the tab. At each split, each side's share is the number of panes it lines up along that split's direction: a side split the same way adds its two halves up, a side split the other way counts its larger half, since those sit on top of one another. So three side-by-side panes get a third each, and a column holding two stacked panes counts as one column. Each position still goes through the same minimum-size clamp a drag or a resize key uses, so no pane is squeezed below its minimum. It is in the command palette as <em>Resize all panes equally</em> and ships unbound.",
    steps: [
      "Split a pane right, then split the new pane right again. The columns are a half and two quarters.",
      "Run <em>Resize all panes equally</em> from the command palette. All three columns are the same width.",
    ],
    media: [
      { kind: "compare", before: "equalize-panes-before", after: "equalize-panes", aligned: true, caption: "Four panes after three splits, before and after <em>Resize all panes equally</em>: the half and two quarters become three equal columns, and the last column's two panes stay half each. Upstream has no such action, so its tab stays as the before shot." },
    ],
    upstream:
      "Asked in #4456, marked Help Wanted in 2020, with no pull request. #6002, splitting into equal sizes as you split, is a different ask and is not covered.",
  },

  "taskbar-tab-badge": {
    problem:
      "Every Terminal window has the same taskbar button, so with two or three open there is no telling which is which without hovering each one. The profile icons that tell the tabs apart inside a window never reach the taskbar.",
    how:
      "With <code>showTabIconOnTaskbar</code> on, the window puts the focused tab's icon on its taskbar button as an overlay badge, the small icon Windows draws in the button's corner. It follows the focused tab: switching tabs, or a pane in another profile taking focus, changes it. The icon is the one the tab draws. A profile image is scaled down to badge size, an exe or dll icon is extracted, and a glyph or emoji icon, the default profile icon included, is rendered to an icon first. A web image, or a file that does not load, leaves no badge. Turning the setting off clears it. The toggle is in Settings, Appearance, under System integration.",
    steps: [
      "Turn on <em>Show the tab's icon on the taskbar button</em> in Settings, Appearance.",
      "Open tabs in two profiles with different icons and switch between them. The badge on the taskbar button follows.",
    ],
    settings: [
      { key: "showTabIconOnTaskbar", def: "false", note: "Badge the window's taskbar button with the focused tab's icon." },
    ],
    media: [
      { kind: "compare", before: "taskbar-tab-badge-off", after: "taskbar-tab-badge", small: true, caption: "The same window's taskbar button with the setting off, as upstream draws it, and on, with the icon of the focused tab, which runs Claude Code. Drawn larger than on a real taskbar." },
    ],
    notes: [
      "Windows hides overlay badges when <em>Show badges on taskbar apps</em> is off in its taskbar settings.",
    ],
    upstream:
      "Asked in #1871 in 2019 and kept on the backlog, with #2299 and #10792 closed as its duplicates, and no pull request. Replacing the whole taskbar icon (#6556) was closed as not planned; the #1871 thread notes a pinned app takes its icon from its shortcut, and turned to the overlay badge instead.",
  },

  "small-knobs": {
    problem:
      "Several small behaviours were fixed in code or reachable only by hand-editing a theme. The resize-pane keys always moved a divider 5%. Closing the last tab always closed the window. Nothing showed a tab's number, so Ctrl+Alt+7 meant counting. The tab icon and close button could only be hidden through <code>theme.tab</code>, which the Settings UI cannot write to a built-in theme. And the automatic close confirmation asked as soon as a second tab was open, even when the second tab was Settings.",
    how:
      "<code>paneResizeStep</code> replaces the hardcoded 5%, clamped to 1–50%, and a <code>resizePane</code> binding can carry its own <code>amount</code> that overrides it. <code>showTabIndex</code> draws each tab's position, counting from 1, ahead of its title and its status icons, so the numbers line up in a column down a vertical strip instead of shifting as bells and progress rings come and go. With <code>closeWindowOnLastTab</code> off, closing the last tab opens a new default-profile tab in its place. Tearing the only tab out into another window still closes the window it left, and closing the window itself still closes it. <code>tabIconStyle</code> and <code>tabCloseButton</code> are window settings that override the active theme's <code>tab.iconStyle</code> and <code>tab.showCloseButton</code> when set and defer to it when not. They are deliberately left out of defaults.json, so only you can set them. <code>warning.confirmOnClose</code> gains <code>moreThanTabs</code>, which asks only once more than <code>warning.confirmOnCloseTabThreshold</code> tabs are open. The Settings tab never counts, in that mode or in automatic, because closing it loses nothing. Closing one tab that holds several panes still asks, as it does in automatic.",
    steps: [
      "Settings → Personalization → Tab strip: turn on <code>Show tab numbers</code>. Every tab shows its position.",
      "Settings → Interaction → Window and layout behavior: set <code>Pane resize step</code> to 10. Split a pane and press Alt+Shift+Arrow: each press moves the divider 10%.",
      "Settings → Personalization → Window behaviour: turn off <code>Close the window after closing the last tab</code>, then close the last tab. A new one takes its place.",
      "Back on Interaction, set <code>Show a confirmation dialog before closing tabs or windows</code> to <code>More tabs than a threshold</code>, and choose a number in <code>Warn above this many tabs</code>.",
      "Under Personalization → Tab strip, <code>Profile icon on tabs</code> and <code>Close button on tabs</code> override what the theme says.",
    ],
    settings: [
      { key: "paneResizeStep", def: "5", note: "Percent of the pane per key press, 1–50. A resizePane binding's own amount wins." },
      { key: "showTabIndex", def: "false", note: "Number each tab by its position, from 1." },
      { key: "closeWindowOnLastTab", def: "true", note: "Off, the last tab is replaced by a new one instead of the window closing." },
      { key: "tabIconStyle", def: "—", note: "default, hidden or monochrome. Unset, the theme decides." },
      { key: "tabCloseButton", def: "—", note: "always, hover, activeOnly or never. Unset, the theme decides." },
      { key: "warning.confirmOnClose", def: "\"automatic\"", note: "never, automatic, always, or Mullion's moreThanTabs." },
      { key: "warning.confirmOnCloseTabThreshold", def: "3", note: "How many tabs moreThanTabs allows before it asks. The Settings tab is not counted." },
    ],
    media: [
      { kind: "compare", before: "small-knobs-tab-numbers-upstream", after: "small-knobs-tab-numbers", caption: "Tab numbers before each title, and before the bell a tab shows when its program rang." },
      { base: "small-knobs-settings", caption: "Interaction: the pane resize step, and the close confirmation set to warn only above a tab count." },
    ],
    notes: [
      "The icon and close-button dropdowns show the override, not the value in effect. On a built-in theme the two agree. A custom theme that sets them shows its own value in the window and the default in the dropdown until you change the control.",
      "Tab numbers keep counting past 9, but only the first nine positions have default key bindings.",
    ],
    upstream:
      "microsoft/terminal#17843 (open) asks for a configurable keyboard resize step, measured in rows and columns rather than a percentage. #6276 (open) asks for the window to stay open when its last tab closes. The tab icon and close button were implemented upstream (#8157, #3335) as theme properties with no Settings UI. <code>moreThanTabs</code> extends upstream's own <code>confirmOnClose</code> (#20055).",
  },

  "motion": {
    problem:
      "<code>disableAnimations</code> could only force animations off. There was no way to say \"whatever Windows says\": turning off animation effects in Windows, the switch a browser reports as <code>prefers-reduced-motion</code>, left the Terminal animating anyway. And there was no way to keep the Terminal's animations while Windows had them off.",
    how:
      "<code>motion</code> is <code>system</code>, <code>full</code> or <code>reduced</code>. Under <code>system</code> it reads the Windows animation effects setting, and an old <code>\"disableAnimations\": true</code> still forces animations off, so an existing settings.json behaves exactly as before. The other two values ignore both. The answer goes into XAML's own process-wide switch, <code>Timeline.AllowDependentAnimations</code>, rather than a variable of Mullion's, so the Settings UI (a different DLL) reads the same decision instead of keeping its own copy. Animations that switch doesn't reach are handled by hand: the tab list's content and reorder transitions are removed, the Settings page drill-in transition is dropped, and settings search skips the 333 ms it otherwise waits for an expander to finish opening before it scrolls to a result. The preference is applied when the window starts and on every settings reload.",
    steps: [
      "Open Settings → Personalization and find <code>Motion</code> under Visual style.",
      "Choose <code>Never animate</code> and save. Open, close and reorder tabs: they move without transitions, and pages in Settings switch without sliding in.",
      "Choose <code>Follow Windows</code>, then turn off Windows Settings → Accessibility → Visual effects → Animation effects. Save any setting or open a new window, and the Terminal stops animating too.",
      "Choose <code>Always animate</code> to keep the Terminal's tab and settings animations while the rest of Windows has them off.",
    ],
    settings: [
      { key: "motion", def: "\"system\"", note: "system, full or reduced." },
      { key: "disableAnimations", def: "false", note: "The older switch, now JSON-only. Under system, true still forces animations off; full and reduced ignore it." },
    ],
    media: [
      { kind: "compare", before: "motion-settings-upstream", after: "motion-settings", caption: "Settings → Personalization: upstream has only the Pane animations switch, which does not follow Windows' animation effects; Mullion's Motion offers Follow Windows, Always animate or Never animate." },
    ],
    notes: [
      "Pane split and close animations still check the Windows switch themselves. With animation effects off in Windows, <code>Always animate</code> does not bring those back.",
      "The old Pane animations toggle is gone from the Settings UI. <code>disableAnimations</code> is still read from settings.json.",
    ],
    upstream:
      "microsoft/terminal#8405 (open) reports that <code>disableAnimations</code> leaves other animations playing, which is the same gap from the other side.",
  },

  "scheme-contrast": {
    problem:
      "\"Automatically adjust lightness of indistinguishable text\" is a profile setting, but whether text needs it is mostly down to the palette. A tuned light scheme is made worse by it, and colours that were legible come out unreadable, while a low-contrast scheme needs it. A profile that uses one scheme in light mode and another in dark could only give one answer for both.",
    how:
      "A scheme may carry <code>adjustIndistinguishableColors</code>, with the same values as the profile setting. Precedence: a value set on the profile's own appearance wins, then the active scheme's, then <code>profiles.defaults</code> and the built-in default, <code>automatic</code>. So a scheme beats a default you set once for everything, but never a choice you made on one profile. The scheme that counts is the one in use right now, so with a light/dark pair the answer changes when Windows does. A scheme with no value writes no key, so existing schemes save byte for byte as before. In the Settings UI the choice is on the scheme's own page, below Set color scheme as default, and <code>Use the profile's setting</code> means the scheme has no opinion. It is greyed out on built-in schemes, which can't be edited.",
    steps: [
      "Open Settings → Profiles → Color schemes and pick a scheme you added. Built-in schemes are read-only, so duplicate one first if you need to.",
      "Set <code>Automatically adjust lightness of indistinguishable text</code> to <code>Never</code> and save.",
      "In a profile that uses the scheme, print text close to its background, e.g. <code>printf '\\e[34;44m blue on blue \\e[0m\\n'</code>. It stays exactly as the palette draws it.",
      "Set the scheme to <code>Always</code> instead. The same text is lightened or darkened until it can be read.",
      "Set the option on the profile itself, under Profiles → your profile → Appearance, and the profile's value wins over the scheme's.",
    ],
    settings: [
      { key: "schemes[].adjustIndistinguishableColors", def: "—", note: "never, indexed, always or automatic. Unset, the profile decides." },
      { key: "profiles.defaults.adjustIndistinguishableColors", def: "\"automatic\"", note: "Upstream's profile setting. A scheme's value now beats it; a value on the profile itself still beats the scheme." },
    ],
    media: [
      { base: "scheme-contrast-compare", caption: "The same foreground-on-background grid under one scheme, set to Never on the left and Always on the right." },
      { base: "scheme-contrast-setting", caption: "The setting on a colour scheme’s page, with Use the profile’s setting as the no-opinion choice." },
    ],
    notes: [
      "An unfocused appearance that sets nothing takes the scheme's value, even when the focused appearance set its own.",
      "Powerline and Nerd Font separators (U+E0A0–U+E0A3, U+E0B0–U+E0D7) and block elements (U+2580–U+259F) are shapes drawn in the neighbouring segment's color, so the adjustment skips them in every mode. Upstream lightened a segment's arrow tip or rounded cap until it no longer matched the segment. Text in the same colors is still adjusted. xterm.js exempts the same glyphs from its minimum contrast ratio.",
    ],
    upstream:
      "microsoft/terminal#14940 and #15452 (both open) are about the adjustment misfiring, #15452 on a light scheme. Neither proposes letting the scheme decide. #15489 (powerline glyphs recolored) was closed with advice to turn the adjustment off; #18617 (block-element progress bars) closed with no change.",
  },

  "profile-order": {
    problem:
      "The Settings UI had no way to reorder profiles. The standing advice was to reorder <code>profiles.list</code> by hand in settings.json. Since the dropdown got a layout of its own there have also been two orders: the dropdown shows profiles one way, while Ctrl+Shift+1–9 and <code>newTab</code>'s <code>index</code> still count <code>profiles.list</code>. So the shortcut labels down the menu read 4, 7, 3, 1, and which profile Ctrl+Shift+2 opens depends on the order the profiles happened to be created in. Moving a profile to the top of the Dropdown Menu page moves it in the menu and nowhere else.",
    how:
      "The dropdown is the authority, and <code>profiles.list</code> follows it. The dropdown is walked depth-first: a profile inside a folder is counted where the folder sits, a matcher contributes the profiles it matches in list order, and \"remaining profiles\" expands, in list order, to whatever no other entry claimed. A profile that appears twice counts where it first appears. The profiles the dropdown shows are then put back into the slots they already occupy in the list, so hidden and orphaned profiles never move. This runs when settings load, so the shortcuts number profiles the way the dropdown shows them even before anything is saved, and after every edit in the Settings UI, so moving an entry on the Dropdown Menu page reorders the Profiles page. It also works the other way. Dragging a row on the Profiles page, by the gripper in its left padding, becomes a dropdown edit: the dropdown's own profile entries are sorted to match, a profile dropped beside an explicit entry gets an entry of its own there, and an explicit one dropped among the remaining profiles loses its entry. A drop the dropdown can't express, such as a profile dropped into a matcher's group it doesn't match, snaps back to where the dropdown puts it, and the list shows that.",
    steps: [
      "Open Settings → Profiles. Under Terminal profiles, every row has a gripper at its left edge (tooltip: Drag to reorder).",
      "Drag a profile by its gripper to a new place and save.",
      "Open the new-tab dropdown. The profiles are in the order you set, and the Ctrl+Shift+N labels count straight down it.",
      "Open Settings → Dropdown Menu, move an entry or put a profile in a folder, then go back to Profiles: the list has reordered to match.",
      "Press Ctrl+Shift+2. It opens the second profile the dropdown shows.",
    ],
    media: [
      { kind: "compare", before: "profile-order-drag-upstream", after: "profile-order-drag", caption: "Terminal profiles on the Profiles page: upstream's rows have no handle to reorder them by; Mullion's rows carry a gripper, and here PowerShell is lifted mid-drag on its way down the list." },
      { base: "profile-order-dropdown", caption: "The new-tab dropdown. The Ctrl+Shift+N labels count 1, 2, 3 down the menu, in the order it shows." },
    ],
    notes: [
      "With the default dropdown, which is nothing but remaining profiles, the dropdown's order is the list's order, so a drag simply reorders <code>profiles.list</code>.",
      "Profiles inside folders are numbered in the order the menu walks them, folder contents included, so Ctrl+Shift+3 can open a profile you only see after opening a folder.",
      "Hidden profiles stay where they are and get no number. On the Profiles page they carry a badge: Hidden from the dropdown menu.",
      "Reordering is mouse-only for now. There is no keyboard way to move a row.",
    ],
    upstream:
      "This is microsoft/terminal#8914, \"Profile reordering for Settings UI\": open since January 2021, labelled Help Wanted and Area-SettingsUI, with 51 comments. The maintainers' workaround has been to reorder <code>profiles.list</code> in settings.json by hand. The issue's design notes floated dragging the profiles' NavigationView items, with a gripper icon so the dragging is discoverable, or an index box on each profile's page, and suggested deprecating <code>hidden</code> once reordering existed. Commenters asked for a keyboard way to move a profile, such as Alt+Up/Down. In December 2025 a maintainer called the Ctrl+Shift+# order not following the New Tab Menu \"probably the last thing we should fix before closing this issue out\", and asked how numbering should work across folders, matchers and remaining profiles. Against that list, Mullion has drag-to-reorder with a gripper, on the Profiles page's rows rather than in the navigation pane, where profiles no longer sit. It has no keyboard reordering. The order follows the new-tab dropdown in both directions, numbered depth-first through folders, with matchers and remaining profiles expanded in list order. And <code>hidden</code> stays: hidden profiles keep their slot and get no number. No upstream PR implements any of it.",
  },

  "focused-notifications": {
    problem:
      "A desktop notification (OSC 777, or a bell set to notify) is thrown away when the window has focus and the pane that sent it is the active one. For a shell that's right. For tmux, zellij or shefrd in that pane it isn't: they send notifications about their own panes, which the Terminal can't see, so the notifications are lost exactly while you are working in the multiplexer. A multiplexer's own \"send a test notification\" button looks broken every time, because the test is sent from the pane you're looking at.",
    how:
      "<code>compatibility.notifyWhenFocused</code> is a profile setting that sits next to <code>compatibility.allowOSC777</code>. When it is on, the focused-and-active check is skipped for that profile's panes, so a notification shows whether or not you're looking at the pane. It covers everything that goes through the Terminal's desktop-notification path, OSC 777 and the bell notification alike. It is off by default, which is upstream's behaviour.",
    steps: [
      "Open Settings → Profiles, pick the profile you run a multiplexer in, and go to Terminal Emulation.",
      "Turn on <code>Allow OSC 777 (Desktop Notification) to show toast notifications</code>, then <code>Show notifications from the pane you are looking at</code>, and save.",
      "With the window focused and that pane active, run <code>printf '\\e]777;notify;Build;Finished\\a'</code>. A notification appears, even though you're looking at the pane.",
      "Turn the switch off and run it again. Nothing appears, which is what upstream does.",
    ],
    settings: [
      { key: "compatibility.notifyWhenFocused", def: "false", note: "Show this profile's notifications even from the active pane of a focused window." },
      { key: "compatibility.allowOSC777", def: "false", note: "Upstream's: whether applications may send OSC 777 notifications at all." },
    ],
    media: [
      { kind: "compare", before: "focused-notifications-setting-upstream", after: "focused-notifications-setting", caption: "Profiles → Terminal Emulation: upstream's OSC 777 switch is followed by the ENQ response; Mullion adds Show notifications from the pane you are looking at right under it." },
    ],
    upstream:
      "No upstream issue or PR asks for this. Upstream's notification sources are OSC 777 (microsoft/terminal#7718, closed) and the bell notification (#20011, merged). Activity notifications are an open PR, #20014.",
  },

  "about-dialog": {
    problem:
      "The inherited dialog linked to Microsoft's source, docs, release notes and privacy policy. It ran a Store update check that can't apply to a slot (a dev build only ever reported a simulated update), and its Send feedback button went to Microsoft. None of it described the build you were actually running, and there was nowhere to see what had changed since the last one.",
    how:
      "Two tabs. About shows the version, the commit and branch, the build time and the executable path, with Copy build info and links to github.com/aylith-labs/mullion and mullion.aylith.com. Release notes lists the CI builds of main, newest first and the newest expanded. Each is titled by how long ago it was built, with the exact UTC time on hover, and shows its commit, run number and the commits it brought. The one you are running is marked <em>this build</em>. Mullion has no versions of its own, so a version here is a successful build of main, which is the only thing that ever reaches a slot. <code>tools/Write-ReleaseNotes.ps1</code> runs in CI and walks the workflow's earlier successful runs, up to 30. For each build it takes the first-parent commits since the previous one, so an upstream merge is one line rather than every commit it carried, and runs that rebuilt a commit already covered are folded in. The result is compiled into the binary, so a build made anywhere but CI has no notes and says so. The main button is now Report an issue, which opens a new issue on Mullion's tracker. In portable mode, which has no package version, the version line reads <code>source &lt;commit&gt;</code>.",
    steps: [
      "Open the new-tab dropdown and choose About, or run <code>Open about dialog</code> from the command palette.",
      "On the About tab, check the commit and build time, and use Copy build info to put the details on the clipboard.",
      "Switch to Release notes. The newest build is open; expand older ones to see what each brought. Hover a title for the exact time.",
      "Report an issue opens a new issue on github.com/aylith-labs/mullion.",
    ],
    media: [
      { base: "about-dialog-about", caption: "The About tab: the version, commit, branch, build time and executable path, with links to Mullion’s source and docs." },
      { base: "about-dialog-release-notes", caption: "Release notes: one entry per CI build of main, the running one marked this build, each listing the commits it brought." },
    ],
  },

  "settings-window": {
    problem:
      "Upstream opens Settings in exactly one place: a tab, beside your terminals. To change a setting you lose sight of the pane you were changing it for, the Settings tab sits in the tab row as if it were a shell, and getting rid of it again means finding and closing that tab. There is no way to put Settings over the window or beside it.",
    how:
      "<code>settingsUIHost</code> picks the host; the Settings page itself is the same in all three, and only the container differs. <code>\"window\"</code>, the default, runs Settings in a process of their own: if they crash, your terminals and the programs in them go on, and a note in the window you opened them from has a button to open them again. That process is started a few seconds after Mullion and waits without a window, so Settings are there as soon as you ask for them. Their window remembers its own size and place. <code>\"dialog\"</code> centres them over the current window and dims the terminal behind it. The first time it opens at 85% of the window; grips on every edge and corner resize it about its centre, and the size you leave it at is kept in state.json (<code>settingsDialogWidth</code>/<code>settingsDialogHeight</code>), so it opens at that size next time instead of changing shape with each page. The page scrolls inside the box, and the Close button (which Esc presses) closes it. <code>\"tab\"</code> is upstream's way: another tab beside your terminals.",
    steps: [
      "Open Settings → Interaction and find <code>Open settings in</code>.",
      "Choose <code>A dialog over the window</code>. Close Settings, then press <code>Ctrl+,</code> in a pane: it comes up over the terminal instead of as a tab.",
      "Drag any edge or corner of the dialog to resize it, press Esc, and open it again — it comes back at the size you left it.",
      "Choose <code>Its own window</code> and press <code>Ctrl+,</code>: Settings opens as a separate window, and no shell in it.",
    ],
    settings: [
      { key: "settingsUIHost", def: "\"window\"", note: "tab, dialog, or window. Honoured by <code>openSettings</code> with target <code>settingsUI</code>, which is what <code>Ctrl+,</code> runs." },
    ],
    media: [
      { kind: "compare", before: "settings-window-dialog-upstream", after: "settings-window-dialog", caption: "Settings as a dialog over the window, with the terminal still there behind it." },
      { base: "settings-window-option", caption: "Open settings in, on the Interaction page, with its three choices." },
    ],
    notes: [
      "<code>{ \"action\": \"openSettings\", \"target\": \"settingsUITab\" }</code> always opens a tab in the current window whatever <code>settingsUIHost</code> says, for a binding that should keep the old behaviour.",
      "A tab and a dialog run inside Mullion. If Settings have crashed it from there, this build opens them in their own process from then on, whatever the setting says.",
      "The dialog's size is view state, so it lives in state.json, not settings.json, and resizing it is never an unsaved change. Only the size is kept: the dialog is always centred on the window it opens over.",
    ],
    upstream:
      "Asked for upstream as microsoft/terminal#9863. The team kept Settings as a tab, citing VS Code, and pointed to tab tear-off as the way to get it into a window of its own.",
  },

  "settings-save": {
    problem:
      "In upstream's Settings UI, Save and Discard changes are always enabled, so they say nothing about whether anything is unsaved, and a dropdown changed three pages ago leaves no trace you can see. Close Settings with edits pending and they are gone without a word — an evening of rebinding keys included.",
    how:
      "Whether there is anything to save is decided by one thing: a fingerprint of exactly the bytes a save would write, compared with the fingerprint taken when the editor's copy of the settings was made. Change notifications only decide <em>when</em> to look (within 120 ms of a change), and a once-a-second sweep while the page is loaded catches edits that raise no notification. Hovering Save or Discard changes lists the differences one per line, such as <code>profiles › PowerShell › fontSize: 10 → 12</code>, up to 20 lines; the list comes from diffing the serialized settings against the clean copy, with profiles, schemes and actions matched by name, id or keys so an entry is named rather than numbered. The <code>Auto-save</code> switch left of Save writes every change as it is made and disables both buttons while it is on; the reload that write sets off is recognised as its own and does not rebuild the page under your cursor. With auto-save off, closing Settings with unsaved changes is refused once, with a line in the footer saying so; closing again discards them. That applies to the dialog's Close button and Esc, and to closing a Settings tab or pane.",
    steps: [
      "Open Settings. Save and Discard changes are greyed out.",
      "Change a dropdown, say Startup → Default profile. Both buttons come alive.",
      "Hover Save: the tooltip names the setting and its old and new value.",
      "Try to close the Settings tab. It stays, and the footer reads <em>You have unsaved changes. Save them, or close again to discard them.</em> Close again to discard.",
      "Turn on <code>Auto-save</code> beside Save. Both buttons go grey, and every change from now on is written to settings.json straight away.",
    ],
    media: [
      { kind: "compare", before: "settings-save-tooltip-upstream", after: "settings-save-tooltip", small: true, caption: "Hovering Save with a change pending: upstream's tooltip only says Save all unsaved settings; Mullion's lists exactly what a save would change, old value to new." },
      { base: "settings-save-close", caption: "Closing with unsaved changes is refused once, and the footer says why." },
    ],
    notes: [
      "The auto-save switch is editor chrome, kept in state.json as <code>settingsAutoSave</code> (off by default) rather than in settings.json — otherwise turning it on would itself count as an unsaved change.",
      "Switching pages does not mark pending edits as clean; the baseline is taken only when the editor's copy is genuinely new — on open, after Save, after Discard and after a reload.",
      "Changes are listed in the tooltip but not yet marked on the pages themselves.",
      "Every settings reload used to lay the window's tab strip out again, which takes the tab content out of the window and puts it back. A Settings tab came back scrolled to the top with nothing focused, so with auto-save on, ticking a box halfway down a page threw you back to its first row. The layout is now redone only when the tab position or <code>showTabsInTitlebar</code> changes.",
    ],
    upstream:
      "Disabling Save and Discard until something changes is microsoft/terminal#12424, still open. Warning before closing Settings with unsaved changes was asked for in #12750, closed as a duplicate of #10627, which is still open.",
  },

  "fork-marks": {
    problem:
      "Every row in the Settings UI is drawn the same way whether Microsoft shipped it or this fork added it. That hides the divergence at exactly the moment it matters — when you are deciding whether to change something, or looking it up in upstream's documentation and finding nothing there.",
    how:
      "Each card or group that exists only in Mullion is marked in the page markup; the list came from diffing the setting keys against upstream rather than from memory. <code>aylith.imprint</code> draws a small diamond in the accent colour beside the setting's name on every such row, and flipping it redraws the cards already on screen rather than waiting for the next page. A group carries the mark on its header, and the pages that are Mullion's from top to bottom — Session Restore, Link Tooltip and Integrations — get it once, on their navigation entry, instead of on every row. <code>aylith.imprintJsonOnly</code> draws the same diamond hollow, in the secondary text colour, on a setting upstream has but exposes nowhere in its own UI; on Personalization, <code>Profile icon on tabs</code> and <code>Close button on tabs</code> carry it. A row has at most one of the two, since a setting either exists upstream or it does not.",
    steps: [
      "Open Settings → Compatibility. <code>Mark features added by this fork</code> shows a ◆ beside its own name when it is on, because it is one of them.",
      "Turn it on. The diamond appears on every Mullion setting, and after Session Restore, Link Tooltip and Integrations in the navigation pane.",
      "Turn on <code>Mark settings upstream hides in JSON</code> too, then open Personalization and find the hollow ◇ beside <code>Profile icon on tabs</code>.",
      "Open Documentation → Provenance marks for what each mark means.",
    ],
    settings: [
      { key: "aylith.imprint", def: "false", note: "Draw ◆ beside settings that exist here but not in Windows Terminal." },
      { key: "aylith.imprintJsonOnly", def: "false", note: "Draw ◇ beside settings Windows Terminal has but only exposes in settings.json." },
    ],
    media: [
      { kind: "compare", before: "fork-marks-compat-upstream", after: "fork-marks-compat", caption: "The two switches on Compatibility, each carrying the fork’s own mark, with the same mark on the pages it added." },
      { base: "fork-marks-page", caption: "Personalization with both marks on: hollow ◇ on settings upstream hides in JSON, ◆ on the fork’s own." },
    ],
    notes: [
      "The marks are hidden from UI Automation, so a screen reader does not read a stray diamond after every name — which also means an automated check cannot count them; they have to be checked on screen.",
      "The same marks are what the Settings filter uses to decide what is Mullion's.",
    ],
  },

  "settings-accordions": {
    problem:
      "The pages this fork added were long runs of loose cards: Link Tooltip was thirteen of them, four of which were a master switch and the three settings it gates. And where upstream does group settings, pressing Save or Discard snapped every group shut, as did going to another page and back — the group you had opened to change something closed the instant you committed the change.",
    how:
      "A group puts its master control in the collapsed header and the settings it gates as rows inside; each row repeats the gating condition itself, so the header stays clickable when the master switch is off. Link Tooltip's own settings are now three groups — <code>Make links clickable</code>, <code>Timing and size</code> and <code>Show buttons on the link tooltip</code> — and a rule's editor folds its four overrides into one. Whether a group is open is recorded per group in state.json (<code>expandedSettingsGroups</code>), keyed on the group's element name and, where a page hosts the same settings twice, the name of what surrounds it: Profiles → Appearance holds two copies of the appearance settings, and by bare name opening Color scheme under one also opened it under the other. A group you never touched is not recorded at all, so it still starts open or closed as its page defines.",
    steps: [
      "Open Settings → Link Tooltip and expand <code>Timing and size</code>.",
      "Change a value inside it and press Save. The page rebuilds and the group is still open.",
      "Go to another page and come back: still open.",
      "Close the Terminal and start it again. Settings → Link Tooltip opens with that group expanded.",
    ],
    media: [
      { base: "settings-accordions-linktooltip", caption: "Link Tooltip as groups, one of them open, each master switch in its header." },
    ],
    notes: [
      "Expansion is view state, so it lives in state.json and is never an unsaved change.",
      "A group that carries the ◆ mark carries it on its header, so moving Mullion's settings into a group does not lose the mark.",
    ],
    upstream:
      "The expander control and the first grouped pages are upstream's (microsoft/terminal#20200, #20232). Remembering which groups are open is not.",
  },

  "settings-nav": {
    problem:
      "Upstream's Settings sidebar is one ungrouped list, and its search box lives in a slot that turns into an icon you have to click whenever the pane is collapsed. Most pages also print a description under nearly every row, and on some pages those run to four lines, burying the settings they describe.",
    how:
      "Pages sit under headings — STARTUP, BEHAVIOR, APPEARANCE, COMMANDS, PROFILES, ADVANCED and HELP — still as one list; with the pane collapsed the headings disappear but the gap between runs of icons stays, so the grouping still shows. The search box is a plain box: above the first heading while the pane is open, beside the breadcrumb while it is closed. Focusing or clicking it while it is empty offers the last ten settings you reached through it, newest first, and choosing one goes there exactly as a live result does. Descriptions are off by default and come back with <code>Show descriptions</code> in the ⋮ menu beside the filter button. With them off, every row that has one gets a small circled help badge beside its name that shows the description on hover; the badge disappears while descriptions are drawn, so the same text never appears twice. The same menu opens settings.json and chooses between following Windows' animation setting and reduced motion. The button that collapses the pane shows a sidebar rather than a hamburger.",
    steps: [
      "Open Settings. The navigation is grouped under STARTUP, BEHAVIOR and the rest, with Documentation alone under HELP.",
      "Hover the small circle beside a setting's name to read its description.",
      "Open the ⋮ menu beside the filter button and tick <code>Show descriptions</code>: the descriptions print under each row and the circles go away.",
      "Search for a setting, choose a result, then click into the empty search box again — that setting is first in the list it offers.",
      "Collapse the pane with the sidebar button at its top. The search box moves beside the breadcrumb and stays typeable.",
    ],
    media: [
      { kind: "compare", before: "settings-nav-pane-upstream", after: "settings-nav-pane", caption: "The grouped navigation pane, with the search box above the first heading." },
      { base: "settings-nav-help", caption: "Descriptions off: the help badge beside a setting shows its description on hover." },
    ],
    notes: [
      "Both the descriptions choice and the search history are kept in state.json (<code>settingsShowDescriptions</code>, <code>settingsSearchHistory</code>), so neither counts as an unsaved change.",
      "Results that lead to a particular profile, colour scheme or Dropdown Menu folder are not kept in the history, because no stored string can rebuild them.",
    ],
  },

  "settings-filter": {
    problem:
      "Mullion's settings are spread through upstream's pages, so answering \"what does this fork actually add?\" — or the reverse, \"what here would Windows Terminal's documentation cover?\" — meant reading every page and every row.",
    how:
      "The filter button offers <code>All settings</code>, <code>Windows Terminal</code>, <code>Mullion</code> and <code>Experimental</code>, and turns accent with the filter's name beside it while one is on. Rows are judged by the marks they already carry — the fork mark and the experimental tag, on the row or on the group it sits in — plus the five pages Mullion added outright: Activity, Documentation, Integrations, Link Tooltip and Session Restore. Under Mullion or Experimental, an upstream group holding one matching row stays, showing only that row; a section heading goes once everything under it is hidden; navigation entries with nothing left go too, along with any heading left empty. Under Windows Terminal, an experimental upstream setting still counts as upstream's. Profiles and Color schemes are lists of pages rather than settings and are left whole, and if the page on screen drops out of the list the window moves to the first page still in it. Search results and recent searches honour the filter. Rows are hidden before the page is laid out, so a hidden row leaves no gap.",
    steps: [
      "Open Settings. With the navigation pane open, the filter button sits beside the menu button at the top of the pane.",
      "Choose <code>Mullion</code>. The navigation shrinks to the pages that hold Mullion settings, and each page shows only those rows.",
      "Open Interaction: only Mullion's rows are left, inside whichever groups hold them.",
      "Type in the search box: only Mullion settings come up.",
      "Choose <code>Windows Terminal</code> for the reverse, or <code>All settings</code> to put everything back.",
    ],
    media: [
      { base: "settings-filter-menu", caption: "The filter’s four choices, beside the menu button." },
      { base: "settings-filter-mullion", caption: "Filtered to Mullion: the navigation and the page keep only what this fork added." },
    ],
    notes: [
      "The choice is kept in state.json (<code>settingsViewFilter</code>), not settings.json, so changing it is never an unsaved edit, and it survives a restart.",
      "With the pane collapsed to its icons, the filter button moves back beside the search box in the page header.",
    ],
  },

  "shortcut-search": {
    problem:
      "The Shortcuts page lists every action, in a list long enough that finding one means scrolling and reading. There was no way to ask what a key does either — which action is on <code>Ctrl+Shift+W</code>, or everything that uses Alt — short of reading every chord.",
    how:
      "The box above the list filters as you type, with the fuzzy matcher already in the project: space-separated terms must all match, each as an ordered, case-insensitive subsequence, and the best matches rank first. Matched characters are drawn bold. A leading <code>@</code> matches key chords instead of names, each chord on its own so a match cannot run across two bindings. Modifiers can be typed in any order and abbreviated: <code>@shaltctrl</code> is read as <code>sh alt ctrl</code>, so it finds <code>ctrl+alt+shift</code> bindings, and the key caps that matched are drawn bold. The list's height follows the window, so a tall window shows a full list rather than stopping at a fixed height.",
    steps: [
      "Open Settings → Shortcuts.",
      "Type <code>split</code> in the search box. Only the split-pane actions are left, with the matched letters in bold.",
      "Clear it and type <code>@ctrl shift</code>: every action bound to a chord with both modifiers, those caps in bold.",
      "Type <code>@shaltctrl</code> to find <code>ctrl+alt+shift</code> chords without spelling them in order.",
    ],
    media: [
      { kind: "compare", before: "shortcut-search-name-upstream", after: "shortcut-search-name", caption: "Filtering by name: the matched letters in bold." },
      { base: "shortcut-search-chord", caption: "An @ search by key chord, with the matching key caps in bold." },
    ],
    notes: [
      "The Windows key cap is drawn as an icon rather than text, so <code>@win</code> filters correctly but that one cap is not bolded.",
      "When nothing matches, the page says <em>No shortcuts match your search.</em> rather than showing an empty list.",
    ],
    upstream:
      "Searching the actions list by name is microsoft/terminal#11630, still open.",
  },

  "in-app-docs": {
    problem:
      "Every Learn more link in upstream's Settings UI leaves the app for a website. For this fork that is worse than inconvenient: two of them promised explanations of features upstream does not have, so the page they opened could not describe them, and the regular-expression link pointed at .NET's reference for patterns that are actually run through ICU. Most of what Mullion adds had no documentation anywhere.",
    how:
      "The same topics are on the web at <a href='docs/'>mullion.aylith.com/docs</a>, rendered from the very files the app packages, so the two never disagree. Documentation is the last page in the navigation, alone under HELP. It lists ten topics — Keyboard shortcuts, Regular expressions, Extensions, Tabs and the tab strip, Window behaviour, Link tooltips, Integrations, Session restore, Activity log and Provenance marks — each a markdown file packaged with the terminal under <code>Docs\\</code> and drawn by the same renderer as the markdown pane and the link tooltip. Opening one adds it to the breadcrumb, which is how you get back. Links from one topic to another stay in the app. The renderer got proper spacing on the way: gaps after paragraphs and around headings, numbered ordered lists, ruled-off top headings, striped tables, and a <code>---</code> that actually draws. If a topic's file is missing from the package, the page says so instead of coming up blank. The topics are in settings search too, so searching for one opens it.",
    steps: [
      "Open Settings and choose Documentation, under HELP at the bottom of the navigation.",
      "Open Link tooltips, then click the link to <em>regular expression</em> in its table — that topic opens inside Settings.",
      "Use the breadcrumb at the top to go back to the topic list.",
      "Go to Shortcuts and click <code>Learn more about shortcuts</code>: it opens the Keyboard shortcuts topic rather than a website. Extensions (<code>Learn more about extensions</code>) and the Dropdown Menu's profile matcher (<code>Learn more about regular expressions</code>) do the same.",
    ],
    media: [
      { base: "in-app-docs-list", caption: "The Documentation page and its topics." },
      { base: "in-app-docs-topic", caption: "A topic open, with the breadcrumb back to the list." },
    ],
    notes: [
      "The regular-expressions topic corrects what the old link implied: the profile matcher's patterns are ICU, not .NET, and they must match the whole value — <code>Ubuntu</code> does not match <code>Ubuntu 22.04</code>, <code>Ubuntu.*</code> does.",
    ],
  },

  "activity-log": {
    problem:
      "A console window appears and nothing can say where it came from. With the terminal set as the default console host, any console program anything starts opens as a tab, and once it has closed there is no record of what it was or who started it. Upstream's answer to mysterious default-terminal launches is ETW logging (#11537), which only helps if a trace session was already running before the window appeared — exactly the situation you are not in when something surprises you.",
    how:
      "Each spawn site appends one JSON line to <code>activity.jsonl</code> beside <code>settings.json</code>, so the Dev and Test slots keep separate logs. Recorded: profile launches, with the working directory actually handed to <code>CreateProcessW</code>; console programs handed over by default-terminal delegation, whose command line is read back from the client process and whose parent is named; the terminal's own hidden background helpers (the promotion helper and the CI-poll task reconcile, logged as going through <code>wscript.exe</code>, so a hidden launch that turns visible is a bug rather than a mystery); and every control pipe request. Nothing on a launch path touches disk: the line is formatted on the caller's thread, queued, and appended from a threadpool timer with one <code>WriteFile</code> per batch through <code>FILE_APPEND_DATA</code>, which the OS places at end-of-file atomically — several Terminal processes share one file with no lock. Past <code>activityLogMaxKilobytes</code> the file is renamed to <code>activity.1.jsonl</code> and a new one started; one previous file is kept. The reader tolerates fields an older line lacks and skips a torn last line. Settings → Activity has two tabs. <em>Events</em> has a filter box over program, command line, folder, reason and time at once; Event type, Program and Day lists built from what the log actually holds, each entry with its count; <em>Group repeated events</em> by identical commands, program, event type or day; and switches for command lines and absolute time. <em>Settings</em> has the recording switch, the size cap, and the file's path with <em>Show in Explorer</em>. The <em>Open activity pane</em> command shows the same records, newest first, in a pane beside whatever just surprised you.",
    steps: [
      "Leave <code>Record an activity log</code> on under Settings → Activity → Settings (it is on by default). The <em>Log file</em> row shows where it is written; <em>Show in Explorer</em> opens the folder with the file selected.",
      "Open a few tabs and a split pane, so there is something to read.",
      "Switch to the <em>Events</em> tab. Each launch is a row: time, event, context, command. Hover a row for the exact time, the image path, the folder and what started it.",
      "Set <em>Group repeated events</em> to <em>Identical commands</em>. Repeats collapse into one row with a count and when the first was seen.",
      "Type part of a program name into the filter box, or pick a program or a day from its list, to narrow it further.",
      "From the command palette, run <em>Open activity pane</em> for the same list in a pane.",
    ],
    settings: [
      { key: "activityLog", def: "true", note: "Record every process started and every console program handed over. Command lines are written whole, so an argument holding a token lands in the file." },
      { key: "activityLogMaxKilobytes", def: "4096", note: "Size at which <code>activity.jsonl</code> rotates to <code>activity.1.jsonl</code>. Values below 64 are treated as 64." },
    ],
    media: [
      { base: "activity-log-events", caption: "Settings → Activity, grouped by identical commands: repeats are one row with a count and when the first was seen." },
      { base: "activity-log-pane", caption: "The activity pane beside a shell." },
    ],
    notes: [
      "Nothing is written until settings have loaded, so a crash before then cannot leave a record either way.",
      "The on/off state is a marker file beside the log, not a variable in memory. The library that records is linked separately into each module, and the two records that matter most are raised in a different module from the one that reads settings — with a variable, it compiled, linked and recorded nothing.",
      "Not recorded, on purpose: the working directory of a handed-off console program (Windows does not expose it reliably), the WSL distro probes (started with <code>CREATE_NO_WINDOW</code>, so they cannot produce a window), and a scheduled task firing later, which no in-process hook can see.",
      "The pane reads the newest 4000 entries; the Settings page searches the newest 2000 and lists at most 200 rows, while a group keeps counting past that so its number stays true.",
    ],
    upstream:
      "Upstream added ETW logging for default-terminal handoffs (microsoft/terminal#11537), which is right for reproducing a known problem and keeps nothing unless a trace was already running. Its open \"logging\" issues (#9700, #14018) are about saving terminal output, a different feature.",
  },

  "pipe-activity": {
    problem:
      "The control pipe lets any program running as you type into a pane. Without a record, the only evidence that one did is text appearing in a shell, with nothing saying which program sent it or why. The pipe can't work it out on its own either: it only sees the process on its end, and for every client inside WSL that is a throwaway <code>powershell.exe</code> under <code>wslhost.exe</code>, which names nothing useful.",
    how:
      "Each request becomes a <code>controlPipe</code> event in the activity log: the client's image and pid, its parent, and its whole ancestry as Windows sees it (<code>wslhost.exe 20440 &lt; wsl.exe 1234</code>), stopping at a pid younger than its child rather than naming a stranger who reused it; the request on one line with control characters spelled out, so whether the Enter was sent is visible; and the outcome (<code>ok, 3 panes</code>, or the error it was answered). send-input text is kept in full up to 4096 characters. Since protocol version 2 every request, <code>ping</code> included, must carry non-empty <code>reason</code> and <code>caller</code> strings; one without is refused with <code>missing-reason</code> before anything is done, and the refusal is recorded too. The pipe thread only records and posts a message, so the client has its answer before any UI work happens. On the tab row, a badge appears in every window the first time any request arrives and stays for that window's life; its number counts requests since the list was last opened. The list shows the latest requests, newest first — op, pane, result, reason and caller, with the process chain as the row's tooltip — and folds identical requests (same op, pane and text, from the same program, caller and reason, answered the same way) into one row with a count and when the first came, so a client polling every few seconds is one line. It is as wide as its rows, up to the width of the monitor under the cursor. Its last row, <em>Show all in Activity</em>, opens Settings → Activity filtered to control pipe requests. With <a href='feature.html?id=outside-control'>Outside control</a>, on by default, Mullion also asks you before a program types, runs an action or closes a tab, and the list says what became of each request. The same work added <code>focus-pane</code>, the one op that does move focus: it selects the pane's tab, unzooms the tab if another pane is zoomed, focuses the pane and brings its window up.",
    steps: [
      "Leave <code>controlPipe</code> and <code>activityLog</code> on (both are by default).",
      "From PowerShell, connect to <code>\\\\.\\pipe\\wt-control-&lt;pid&gt;</code> and send <code>{\"op\":\"list-panes\",\"reason\":\"trying the pipe\",\"caller\":\"interactive PowerShell\"}</code> — the snippet under <em>Trying it</em> in <code>doc/control-pipe.md</code> does this.",
      "A badge with a count appears on the tab row. Click it: the request is listed with its reason, caller and client process. Hover the row for the process chain.",
      "Send the same request a few more times. They fold into one row with a count. The list's options turn that off, and switch between time ago and date and time.",
      "Send <code>{\"op\":\"ping\"}</code> with no reason or caller. It is answered <code>missing-reason</code> and listed as refused.",
      "Click <em>Show all in Activity</em> for the full record, already filtered to control pipe requests.",
    ],
    settings: [
      { key: "controlPipe", def: "true", note: "Serve the pipe at all. Off removes the endpoint, and with it everything here." },
      { key: "activityLog", def: "true", note: "Off stops pipe requests being written to the log. The tab-row badge still counts them." },
    ],
    media: [
      { kind: "compare", before: "pipe-activity-badge-upstream", after: "pipe-activity-badge", caption: "The tab-row badge after seven pipe requests nobody has looked at yet." },
      { base: "pipe-activity-flyout", caption: "The list: repeated requests folded into one counted row, a refused request with no reason, and the way through to the full record." },
    ],
    notes: [
      "Every window gets every request: the badge says the pipe is in use, not which window was touched. A window opened later has no badge until the next request.",
      "The text typed through <code>send-input</code> is never put into a trace, because session titles and command lines would end up in telemetry. It is written to the activity log, which is a file in your own package folder and exists so you can see what was typed into your shells and by whom.",
      "Grouping and the time format are per window, and reset when it closes.",
      "This is the badge and the list with <code>experimental.controlPipeAsks</code> off. With it on, which is the default, they are the ones of <a href='feature.html?id=outside-control'>Outside control</a>: rows say whether a request was allowed or refused and why, and open when you press them.",
    ],
    upstream:
      "Upstream has no control pipe to watch: it considered the capability in #9368 and #20106 and passed on both. An open PR (#20461, <code>wtcli</code>) would let a program query a running Terminal.",
  },

  "no-windowless": {
    problem:
      "One process owns the app's single-instance identity, and every later launch hands its command line to that process and exits. If creating a window failed, the error was swallowed and the process carried on with no window at all — alive, idle, and healthy-looking in Task Manager. From then on nothing opened: no window, no error, no crash, nothing in the event log. On 2026-09-05 this kept both slots from opening for nearly seven hours.",
    how:
      "The app already quit when its last window closed, or when startup deliberately created none. It did not cover a window creation that <em>failed</em>, because that exception is swallowed further up the stack, and it did not cover a launch handed over from a second process that produced nothing. A failed creation is now logged rather than lost, and a window only counts once it exists. Both cases arm a watchdog modelled on upstream's 5-second ConPTY handoff timeout: if there is still no window five seconds later, the process quits, and the next launch gets a fresh one. The watchdog returns at once whenever any window exists, so a failure while other windows are open can never put a live session at risk. For processes still running a build without the fix, <code>tools\\Repair-TerminalSlots.ps1</code> finds them from outside. It counts every top-level window a process owns, hidden ones included, rather than trusting <code>MainWindowHandle</code>, which only sees visible windows and would call a Terminal minimised to the notification area a zombie; it gives a process 90 seconds to produce a window before judging it, and lists what each zombie is still holding so the decision to clear it is an informed one. The deploy script's boot check used to skip itself whenever any process was running under the payload — so once a zombie existed, every later deploy quietly stopped verifying. It now clears windowless processes first.",
    steps: [
      "If a slot stops opening entirely, run <code>tools\\Repair-TerminalSlots.ps1</code> before suspecting the build or the settings. It reports every process per slot — healthy, still starting, or <code>NO WINDOW</code> — and changes nothing.",
      "To clear a zombie in the Test slot: <code>tools\\Repair-TerminalSlots.ps1 -Slot Test -Force</code>.",
      "The Dev slot needs <code>-IncludeDev</code> on top of <code>-Force</code>, because a windowless Dev process can still hold a live shell. Check the <code>holds:</code> lines first.",
      "Launch the slot again. A build carrying the watchdog does this by itself: a process left with no window is gone five seconds later.",
    ],
    media: [
      { base: "no-windowless-repair", caption: "Repair-TerminalSlots.ps1 reporting the Test slot: windows counted per process, hidden ones included." },
    ],
    notes: [
      "The script re-reads each process's path immediately before stopping it, and refuses if the pid now belongs to something outside the slot's payload.",
      "Exit code 1 means zombies are still present, so it can gate a script.",
    ],
    upstream:
      "The watchdog is modelled on upstream's 5-second timeout for ConPTY handoff embedding (#20051); the case it covers here, a process left with no window after a failed creation, has no upstream counterpart.",
  },

  "rollback": {
    problem:
      "Promotion kept the outgoing payload only until the new registration was confirmed, then deleted it. That covers a promotion that fails halfway and nothing else — not the one that actually happens, a promotion that succeeds onto a build which then won't start. On 2026-09-06 that left the Dev slot unable to launch with no previous payload on disk, and the fetcher could only ever stage the newest green run, which was the build that had just broken.",
    how:
      "<code>Promote-DevSlot.ps1</code> now rotates the outgoing payload into <code>dev.rollback.1</code>, moving older ones up to <code>dev.rollback.2</code> and beyond, and keeps <code>-KeepRollbacks</code> of them — 2 by default, at most 20, and 0 deletes it as before. A payload is about 200 MB. A kept payload with no <code>build-info.json</code> gets one recording when it was promoted away. Rotation only runs once the new registration has been verified, and if it fails that is reported but never stops the relaunch. <code>Fetch-CIBuild.ps1</code> takes <code>-RunId</code> or <code>-Commit</code> and stages that successful run instead of the newest. <code>-Commit</code> takes any sha prefix, matched against the last 60 successful runs, and refuses an ambiguous one by listing the matches rather than guessing; an unknown sha or run id fails with a message naming it. Naming a run skips the \"already staged something newer\" check, because going back to an older build is the point.",
    steps: [
      "Find the last commit that worked: <code>gh run list --repo aylith-labs/mullion --workflow build.yml --status success</code>.",
      "Stage it: <code>pwsh tools\\Fetch-CIBuild.ps1 -Commit 5c5c73f</code>, or <code>-RunId &lt;id&gt;</code>. It lands in <code>C:\\TerminalSlots\\dev-staged-ci</code>, over anything newer already there.",
      "Close the Dev windows and run <code>C:\\TerminalSlots\\Promote-DevSlot.ps1 -Staged C:\\TerminalSlots\\dev-staged-ci -Marker C:\\TerminalSlots\\dev-pending-ci.json</code>. It waits until every Dev process has exited, and never closes one itself.",
      "The build you went back from is now <code>C:\\TerminalSlots\\dev.rollback.1</code>, and the one before it <code>dev.rollback.2</code>.",
    ],
    media: [
      { base: "rollback-slots", caption: "C:\\TerminalSlots after a few promotions: the live payload, and the builds before it kept beside it." },
      { base: "rollback-fetch", caption: "Fetch-CIBuild.ps1 -Commit with an unknown sha refuses, naming it, before anything is staged." },
    ],
    notes: [
      "The promote button in the Dev window will not offer a build pinned this way: it only offers a staged build newer than the one running, a rule that exists because a stale marker once installed an older build over a newer one. Going back is done with the helper by hand — which is also the only option when the Dev slot won't start at all.",
      "<code>Fetch-CIBuild.ps1</code> needs PowerShell 7: it declares <code>#requires -Version 7.0</code>, so <code>powershell.exe</code> (5.1) refuses to run it.",
      "Run the fetcher again without arguments afterwards, or let the poller do it, to stage the newest build again.",
    ],
  },

  "portable": {
    problem:
      "Running a build of this fork meant registering an unpacked package from a slot folder, which needs Developer Mode — fine on the machine it is developed on, a wall for anyone who just wants to try it. And a ZIP made by hand, outside CI, would be a second build of uncertain source that nothing had ever launched.",
    how:
      "The <em>Portable customer acquisition</em> workflow is started by hand with the id of a <em>Build</em> run. It refuses anything but a completed, successful run on <code>main</code> of this repository whose <em>Unit tests</em> step passed, checks out that exact commit, and downloads that run's own <code>dev-payload</code> artifact instead of building again; the artifact's marker must name the same commit and must not be dirty. From the Test-branded layout in it, upstream's <code>New-UnpackagedTerminalDistribution.ps1 -PortableMode</code> produces an unpackaged folder carrying the pinned Microsoft.UI.Xaml 2.8.4 runtime and a <code>.portable</code> marker, which turns on upstream's portable mode: settings load from a <code>settings</code> folder beside the exe rather than from your profile. Before anything is uploaded, the ZIP is extracted into a fresh folder on the runner and <code>mullion.exe</code> started with a command that writes a proof file; within 45 seconds it must have a window, a <code>settings\\settings.json</code>, and that file. The output is the ZIP, <code>SHA256SUMS</code>, a <code>PAYLOAD.json</code> with every file's size and hash, and a <code>PROVENANCE.json</code> naming the source commit, the run, the XAML package's hash and the three checks that passed. The ARM64 ZIP comes from the <em>ARM64</em> workflow, run on the same commit: it builds on an x64 machine, then runs the unit tests and starts the ZIP on a real ARM64 one. In the app, a portable copy is named <em>Mullion (Portable)</em>, About gives its version as <code>source &lt;commit&gt;</code> because there is no package version to show, and the bar at the bottom of Settings reads <em>Mullion is running in portable mode.</em>",
    steps: [
      "Download <code>mullion-windows-x64-portable.zip</code> (or <code>mullion-windows-arm64-portable.zip</code> on an ARM64 PC) from the newest <code>portable-…</code> release, and check it against that release's <code>SHA256SUMS</code>.",
      "Extract the whole archive into a folder you can write to. Keep the <code>.portable</code> file: it is what keeps settings in that folder.",
      "Run <code>mullion.exe</code>. Its settings are created under <code>settings\\</code> beside it.",
      "Open Settings: the bottom bar says it is running in portable mode. Open About: the version is the source commit it was built from.",
      "To cut a new one, run the <em>Portable customer acquisition</em> workflow with a green Build run's id, and a green ARM64 run's id to add that ZIP. The verified ZIP and its proofs come back as the <code>portable-customer-verified</code> artifact.",
    ],
    media: [
      { base: "portable-settings", caption: "A portable copy’s Settings: the bottom bar says it is running in portable mode." },
      { base: "portable-about", caption: "About in a portable copy: no package version, so the version is the source commit." },
    ],
    notes: [
      "Windows 10 version 2004 or later. It is a portable ZIP, not a signed MSIX installer.",
      "The workflow's artifact is kept for 14 days. Publishing it as a release is a separate step.",
      "LICENSE, NOTICE.md and the Microsoft.UI.Xaml licence travel inside the ZIP.",
    ],
    upstream:
      "Portable mode is upstream's (microsoft/terminal#15051): a <code>.portable</code> file beside the exe moves settings into the install folder. Upstream also publishes unpackaged x64, arm64 and x86 ZIPs with each release. What is added here is the Mullion naming, the commit as the version, and building the ZIP only from a CI run that has already passed, then launching it before it ships.",
  },
};
