// What the home page's Find a feature shows for each feature, in slide order.
// t and d are the short title and text; where one is left out, the catalogue's
// own (features.js) is used. A new feature needs no entry here: it is found
// with its catalogue words, after these. One marked notPublic or maintainer
// never is.
//
// k is more words people may search for, never shown. FIND_SAME has words that
// find each other everywhere.
//
// p is its picture: media/<b>-light and -dark, w by h as shown (.png, or x).
// o leaves out the edges, in pixels of the file: top, right, bottom, left.
window.FIND_SAME = [
  ["picture", "image", "photo", "photograph"],
  ["theme", "scheme"],
  ["color", "colour"],
  ["shortcut", "hotkey", "keybinding"],
  ["setting", "option", "preference", "config"],
  ["clear", "erase"],
  ["bell", "sound", "beep"],
  ["notification", "notify", "alert"],
  ["folder", "directory"],
  ["file", "document"],
  ["search", "find"],
  ["restore", "resume", "reopen", "return"]
];
window.FIND = {
  "kitty-graphics": { t: "Real pictures in the terminal", d: "Programs that speak the kitty graphics protocol draw images in the pane, in full color with transparency. Claude Code uses it for its picture thumbnails.", k: "picture photo sixel icat plot chart thumbnail", p: { b: "home-pictures", w: 1280, h: 720, x: "webp" } },
  "file-previews": { d: "Point at a path to read the file: Markdown, code in color, pictures, PDF, and Word, Excel or PowerPoint without Office. Windows and WSL paths both work.", k: "docx xlsx pptx pdf markdown hover", p: { b: "home-files", w: 1280, h: 720, x: "webp" } },
  "tab-edges": { d: "The tab strip can sit at the top, bottom, left or right of the window. Left and right make it a vertical sidebar you widen by dragging its inner edge, so tabs named after what runs in them stay readable past the first handful.", k: "vertical tabs side sidebar horizontal", p: { b: "home-tab-strip", w: 1280, h: 720, x: "webp" } },
  "image-actions": { t: "Enlarge, copy or save a picture", d: "Click a picture in a pane to open it over the window and zoom in. Right-click to copy it, save it or copy the text in it, or drag it into another program.", k: "copy picture photo zoom clipboard ocr", p: { b: "image-actions-menu", w: 746, h: 431, o: [66, 500, 370, 8] } },
  "program-status": { t: "See which tab is waiting for you", d: "Programs such as Claude Code say what they are doing, and their tab shows it: a ring while they work, a question mark when they wait for you, a check mark when they are done. The taskbar button counts the ones that are waiting.", k: "agent claude working waiting progress spinner", p: { b: "program-status", w: 1016, h: 130, o: [0, 354, 200, 0] } },
  "command-finished": { d: "When a long build ends, Mullion can put a bell on its tab, flash the taskbar button and show a notification with the command, how long it took and whether it failed. Off until you turn it on.", k: "notification alert long build done", p: { b: "command-finished", w: 760, h: 124, o: [0, 610, 206, 0] } },
  "long-scrollback": { t: "Scroll back through a million lines", d: "A pane keeps as many lines as your memory holds, where the limit used to be 32,767. Links and pictures stay with their lines.", k: "infinite scrollback history buffer limit" },
  "resource-use": { t: "See how much CPU Mullion uses", d: "Settings has a page with the CPU time Mullion spends, by thread. Quiet minutes are kept apart from the minutes when a tab is printing.", k: "performance memory usage slow", p: { b: "resource-use", w: 867, h: 371, o: [180, 480, 325, 165] } },
  "click-chords": { d: "Finding a link, making it clickable and deciding what a click does are three separate settings.", p: { b: "click-chords-settings", w: 1554, h: 530 } },
  "settings-save": { d: "Save and Discard stay disabled until a save would actually write something different, and hovering either lists what would change.", p: { b: "settings-save-tooltip", w: 574, h: 252 } },
  "shortcut-search": { k: "keyboard hotkey keybinding", p: { b: "shortcut-search-name", w: 1598, h: 720 } },
  "link-rules": { d: "Rules on the Link Tooltip page change the card link by link: its size, delays, buttons and what a click does. A rule can also turn plain text, such as an issue key, into a link.", p: { b: "link-rules-editor", w: 1606, h: 762 } },
  "color-schemes": { t: "Separate light and dark color schemes", d: "Pick one scheme for light mode and a different one for dark, straight from Settings.", k: "dark light mode theme night palette", p: { b: "color-schemes-settings", w: 1266, h: 643 } },
  "profile-order": { t: "Put your profiles in order", d: "Drag profiles into order on the Profiles page. The new-tab menu and Ctrl+Shift+1 to 9 follow that order.", p: { b: "profile-order-drag", w: 1532, h: 698 } },
  "session-restore-page": { t: "A page for session restore", d: "Which tabs and windows come back after a restart, which programs resume and how often panes are saved, together on one Settings page.", p: { b: "session-restore-page-after", w: 1250, h: 698, o: [62, 0, 0, 0] } },
  "path-smarts": { d: "A path printed inside WSL opens where it was printed: /home and ~/ resolve in the right distribution, and a full stop after a path is not taken as part of it.", k: "linux home path", p: { b: "path-smarts-tilde", w: 1091, h: 750 } },
  "link-card": { d: "The plain hover tooltip became a richer card — configurable delay, a \"how to open\" hint, room for an action button — that flips to whichever side has room and never renders past the pane's edge, on either axis.", p: { b: "link-card-hover", w: 966, h: 750 } },
  "plain-click": { p: { b: "plain-click-hover", w: 606, h: 233 } },
  "slack-links": { t: "Links with a label, Slack style", d: "<url|label> links — the format Slack and many CLIs emit — are one link from bracket to bracket, label included, and open the URL before the pipe instead of a URL with the label stuck to it.", p: { b: "slack-links", w: 930, h: 233 } },
  "caption-close-tooltip": { t: "One tooltip on the window’s Close button", d: "Hover the window’s Close button and one tooltip appears, in the same style as the rest of the app.", p: { b: "caption-close-tooltip", w: 470, h: 190 } },
  "dock-fit": { d: "A quake or docked window gets square corners on Windows 11, so no wedges of desktop show where it meets the screen edge, and gets them back when it stops being docked.", k: "quake", p: { b: "dock-fit-corners-after", w: 1464, h: 360 } },
  "motion": { t: "Choose when things animate", d: "One setting for tabs, panes and Settings: follow Windows, always animate or never animate. Panes never animate when Windows has animations off.", k: "animation reduced motion", p: { b: "motion-settings", w: 1554, h: 260 } },
  "focused-notifications": { t: "Notifications from the pane you’re looking at", d: "A notification from the pane in front of you is normally dropped. A switch on each profile lets it through, which helps when the pane runs a multiplexer.", p: { b: "focused-notifications-setting", w: 1554, h: 280 } },
  "settings-accordions": { p: { b: "settings-accordions-linktooltip", w: 1554, h: 816 } },
  "settings-nav": { p: { b: "settings-nav-pane", w: 2082, h: 1624, o: [66, 0, 0, 0] } },
  "settings-filter": { d: "Pages, groups and section headings with nothing left to show drop out, and search follows the same filter.", p: { b: "settings-filter-menu", w: 520, h: 700 } },
  "in-app-docs": { k: "help manual offline", p: { b: "in-app-docs-list", w: 2082, h: 1624, o: [66, 0, 0, 0] } },
  "scheme-contrast": { d: "A color scheme can say how text too close to its background is adjusted, with the same never / indexed / always / automatic choice the profile has.", k: "readable accessibility", p: { b: "scheme-contrast-compare", w: 1404, h: 452, o: [0, 0, 40, 0] } },
  "session-resume": { t: "Programs return after a restart", d: "Reopening the terminal puts back the programs the panes were running, not just the shells. Agents and multiplexers each have a switch, and you can name other programs.", k: "tmux screen zellij agent claude code codex copilot conversation session reboot running reattach continue history tabs windows restore reopen", p: { b: "resume-toast", w: 1157, h: 138, o: [62, 0, 408, 0] } },
  "link-labels": { t: "Open a link from the keyboard", d: "Ctrl+Shift+O puts a letter on every link on screen; type the letter and the link opens. Two more actions copy the link or show its card instead." },
  "agent-skill": { t: "A skill that teaches agents to use Mullion", d: "Mullion carries the skill a coding agent needs to use the control pipe: when to reach for it, how to find a session, how to type a task into one safely, and scripts that work from Windows PowerShell and from WSL.", k: "claude code" },
  "focus-bell-tab": { d: "A new focusBellTab action selects the next tab, wrapping round, whose bell is showing. Press it again for the next one; with no other tab ringing it does nothing." },
  "equalize-panes": { t: "Even out the panes", d: "The equalizePanes action gives panes side by side the same width, and panes above each other the same height.", k: "equal size resize split balance" },
  "taskbar-tab-badge": { d: "With showTabIconOnTaskbar on, a window's taskbar button carries the focused tab's icon as a small badge, so two Terminal windows can be told apart at a glance." },
  "close-tab-tooltip": { t: "The close button names your key for it", d: "Hover a tab’s close button and it says Close tab, followed by the key you have bound to it." },
  "tab-title-dots": { t: "Long tab titles end in “…”", k: "ellipsis truncated cut off tab name", p: { b: "tab-title-dots", w: 1215, h: 139 } },
  "infobar-follows-pane": { t: "Closing the pane that failed closes its message", d: "When a shell exits with an error, a bar suggests a setting to change. It goes away with the pane it was about." },
  "split-pane-duplicate-command": { t: "Duplicate a pane with a command", d: "wt split-pane -D followed by a command opens a copy of the focused pane and runs that command in it." },
  "scroll-marks-after-clear": { d: "Clear Buffer removes a pane’s marks from the scroll bar along with its text.", k: "clear scroll scrollbar" },
  "settings-accessibility": { d: "The settings page itself is marked as the main landmark, so a screen reader can jump straight to it as well as to the navigation pane beside it.", k: "accessibility narrator nvda" },
  "portable": { t: "A portable ZIP, nothing to install", d: "Mullion can be downloaded as a portable x64 ZIP: extract it anywhere writable, run mullion.exe, and settings stay in that folder — no package registration, no Developer Mode.", k: "download installer usb" },
  "about-dialog": { t: "See which build you are running", d: "About names the build you are running: its commit, when it was built and where it is on disk.", k: "version" },
  "pipe-activity": { t: "See which programs use the control pipe", d: "Every request on the control pipe is recorded: which program sent it, what it asked for, the text it typed and the answer it got.", k: "security audit" },
  "activity-log": { t: "Find out what opened a window", d: "Every program the terminal starts, and every console program Windows hands to it, is written to a log beside settings.json: the time, the full image path and command line, the pid and parent, and why.", k: "history process" },
  "preview-pane": { d: "Show in pane puts a link's whole preview into a pane with room to read it. Let it follow the pointer, and it shows each link you point at." },
  "settings-window": { d: "Settings can open as a tab (as before), as a dialog over the current window that closes with Esc, or in a window of its own that resizes, minimises and has a taskbar entry." },
  "window-dock": { d: "Pin the window to the top, bottom, left or right of the screen at a set share of it, the way quake mode already pins its window to the top.", k: "quake dropdown pin" },
  "small-knobs": { t: "Small settings for tabs and panes", k: "tab numbers index close button resize" },
  "fork-marks": { d: "A small mark on every setting that Mullion added. Off by default, on the Compatibility page." },
  "no-windowless": { t: "A window that fails to open no longer blocks the next", d: "If a window fails to open and no other is left, Mullion quits after five seconds, so the next start works." },
  "one-line-card": { t: "One line about any link", d: "Point at a link: one line says what it is, whether it is still open and whether it waits for you. An arrow opens the whole card, where you can read the comments and change a ticket’s status.", k: "hover tooltip jira github slack ticket pull request status undo pin fields preview", p: { b: "one-line-card-full", w: 860, h: 536 } },
  "integration-previews": { d: "Point at a GitHub, Jira or Slack link to see its title and state. Tokens stay in Windows Credential Manager and go only to the service’s own host.", k: "pull request issue ticket" },
  "wsl-links": { t: "Open links to files inside WSL", d: "A file:// link printed inside WSL opens the right file, in the right distribution.", k: "linux ubuntu path" },
  "icons": { t: "Web and emoji profile icons", d: "Emoji icons are drawn in the taskbar’s jump list, and icons from the web are kept on this PC, so Settings never waits for them." },
  "reopen-windows": { t: "Reopen a closed window", d: "The last ten windows you closed are in a menu, with their tabs, panes and place on the screen. Windows closed one after another all come back at the next start.", k: "undo close recently closed restore session accident mistake lost" },
  "restored-tab-command": { t: "Tabs come back with their command", d: "A tab you opened with its own command, folder and title has them again after a restart, also when the settings changed in between.", k: "restart session layout title command line" },
  "restored-line": { t: "See when a restored pane was saved", d: "The line after a restored pane’s old text says when that text was saved. Point at it to see how long ago, or turn the line off.", k: "session restart date time age scrollback" },
  "window-persist": { t: "Windows reopen where you left them", d: "A new window opens where the last one closed, at the same size.", k: "remember window position size" },
  "defaults": { t: "Quieter defaults", k: "zoom font size wheel search selected text" },
  "control-pipe": { t: "Use panes from a script", d: "Another program can use a local pipe that covers every window: list which tabs and panes exist, read back exactly what a specific pane printed, type into it directly, or run any action a key could trigger — no simulated keystrokes, no guessing which window has focus.", k: "automation api remote control agent script powershell" }
};
