---
name: terminal-fork-diagnostics
description: Diagnose crashes and silent UI failures in this Windows Terminal fork (WinUI 2 / XAML Islands, C++). Use when a build fail-fasts with 0xc000027b or 0xc0000409, when tabs or controls vanish with no crash, when a re-templated control does not render, when a settings page comes up blank, or before theorising about any XAML lifetime, resource-lookup or automation problem. Covers capturing a symbol-resolved first-chance stack with cdb, verifying UI with UI Automation instead of screenshots, and the MUX/UWP traps this repo has already paid for.
---

# Diagnosing this fork

Builds happen in CI and cost ~40 minutes each, so a wrong theory is expensive
and a captured fact is cheap. This skill exists because on 2026-09-08 the same
bug was "fixed" four times by reasoning about XAML from the outside; every cycle
that captured something took one round, and every cycle that guessed took one
and taught nothing.

## Rule zero: capture, don't reason

**A XAML failure in this app almost never fails where you can see it.** The
throw is caught, or it lands a tick later during render, or it is swallowed by a
guard that exists for good reasons. Symptoms lie:

| What you see | What actually happened |
|---|---|
| Fail-fast `0xc000027b`, no frame of ours on the stack | Something threw during **measure/render** on a later tick. `CCoreServices::NWDrawTree` → `CLayoutManager::UpdateLayout`. |
| Controls silently disappear, no crash | An exception **was** thrown and **was** caught — by `_ApplyTabPosition`'s guard, a `CATCH_LOG`, or C++/WinRT's boundary. |
| "It renders nothing" from a screenshot | `PrintWindow` cannot capture DirectComposition content in XAML Islands. It is a capture artifact, not a rendering failure. |
| A screenshot and a UIA snapshot disagree | Believe **UIA for XAML** (the Settings UI, dialogs, cards) and the **screenshot for the terminal surface and the tab strip**. They fail in opposite directions, which is why "just take a screenshot" is not a rule you can apply blind: a Settings dialog that is open, sized and populated photographs as an ordinary terminal window, while a vertical tab strip that is drawn perfectly reports zero `TabItem`s. Both have happened here. Check the one that can see the layer you are asking about. |

So: get the first-chance stack before forming a theory. `scripts/Capture-FirstChance.ps1`
does the whole thing.

```powershell
# Stage the PDBs for the build under test first - without them every frame of
# ours decodes to TerminalApp!DllGetActivationFactory+<offset> and names nothing.
.\tools\Fetch-CIBuild.ps1 -RunId <id> -WithSymbols
.\tools\Refresh-TestSlot.ps1 -NoLaunch

.\.claude\skills\terminal-fork-diagnostics\scripts\Capture-FirstChance.ps1 `
    -Setting tabPosition -From top -To left
```

It launches `mult` in the `-From` state, attaches cdb, flips the setting in
`settings.json` (which hot-reloads: `AppLogic::_RegisterSettingsChange` watches
the folder), and logs every first-chance throw with a stack.

### The window vanished and there is no crash record

**"No Application Error" does not mean "no crash".** A process inherits its error mode,
and with `SEM_NOGPFAULTERRORBOX` (2) in it a crash leaves no event and no dump. Mullion
clears that flag at the start of `wWinMain`. Before you conclude anything from an empty
log, check that the build has that line; one without it depends on how it was started:

| Started by | A crash leaves a record |
|---|---|
| PowerShell `Start-Process`, no `-Environment` | yes, it starts with mode 0 |
| PowerShell `Start-Process -Environment` | only if the shell's own mode lacks the flag. An agent's shell has it (mode 3). |
| node's `spawn` | no. node sets the flag itself, whatever started node. |
| `Invoke-OnOwnDesktop.ps1` (windows-control) | yes for what the script starts, unless the script goes through node |

```powershell
pwsh .\.claude\skills\terminal-fork-diagnostics\scripts\Get-ErrorMode.ps1 -Id <pid>
```

- With a record there is an Application Error event (id 1000), and on this machine a dump:
  `%LOCALAPPDATA%\CrashDumps\mullion.exe.<pid>.dmp`.
- The exit code works without any record. Open the process while it still runs
  (`$p = [Diagnostics.Process]::GetProcessById($id); [void]$p.Handle`) and read
  `$p.ExitCode` once it is gone: `0` is a normal close, `0xFFFFFFFF` is PowerShell's
  `Stop-Process` or .NET's `Kill()`, `0xC…` is a crash and names the exception.

### Reading the log

The gold is not the stack, it is the WIL line just after it:

```
D:\a\terminal\terminal\src\cascadia\TerminalApp\TerminalPage.cpp(715)\TerminalApp.dll!...:
  LogHr(2) tid(107e8) 802B000A
  Msg:[winrt::hresult_error: Cannot find a Resource with the Name/Key TabViewButtonStyle]
```

That is **file, line, HRESULT and message** — the entire diagnosis in one line.
Grep for `LogHr|ReturnHr|Msg:\[` first and only read stacks if those are absent.

| HRESULT | In this codebase it has meant |
|---|---|
| `0x802B000A` | A `{ThemeResource}`/`{StaticResource}` key a template cannot see. |
| `0x8000FFFF` | Adding a XAML element that **already has a parent**. |
| `0x80004005` | Generic `hresult_error` re-thrown at a WIL boundary; look further in. |
| `0xc0000409` | `__fastfail` - a stowed exception that nothing caught. |

### Make the next failure measure itself

When a fix might not work, ship the fix **and** a log line that states the
outcome in numbers. `restored 0 of 1 tabs` turned a third guess into a
one-cycle answer. A silent failure is the bug's best defence; take it away.

## Verify with UI Automation, not screenshots

`scripts/Get-UiaSnapshot.ps1` reports control types, names and bounding
rectangles for the Test slot's window. Geometry is proof; a screenshot is not:

```powershell
# Requires Windows PowerShell 5.1 - UIAutomationClient is not in pwsh 7.
powershell.exe -NoProfile -File .\.claude\skills\terminal-fork-diagnostics\scripts\Get-UiaSnapshot.ps1
```

Counting `TabItem` before and after an action is how the vanishing-tabs bug was
pinned down, and how each attempted fix was scored (`1,0,0,0,0`).

**Two traps in the tooling itself.** UIA `Invoke()` on a `SettingsCard` silently
does nothing - `SettingsCardAutomationPeer` advertises the Invoke pattern but
`ButtonBaseAutomationPeer` supplies no `IInvokeProvider`, so an automated click
on a settings card proves nothing either way. And `FindFirst` by name alone will
happily return a `Text` element that shares the name with the `Button` you
wanted; always pair the name with a `ControlType`.

To open the Settings UI without touching the keyboard, post the system-menu
command (`WM_SYSCOMMAND`, id `4096`) rather than synthesising `Ctrl+,`.

## Traps this repo has already paid for

**MUX's Generic.xaml helper styles are `x:Name`, not `x:Key`.**
`TabViewButtonStyle` and `TabViewScrollViewerStyle` resolve inside MUX's own
dictionary and nowhere else. A copy of a MUX template living in an app
dictionary cannot reference them - the lookup throws `0x802B000A` part-way
through expanding the template. Copy the *markup* you need, never the key.

**A half-expanded ControlTemplate kills the window one tick later.** If template
expansion throws, the control keeps the broken visual tree; XAML fails on the
next measure with no catchable frame. Whenever a template is applied inside a
`try`, the `catch` must `ClearValue(FrameworkElement::StyleProperty())` so a bad
template degrades instead of fail-fasting.

**An explicit `Style` does NOT remove a control's default template.** UWP applies
the built-in style from `DefaultStyleKey` underneath `FrameworkElement::Style`,
so a `Style` with no `Template` setter layers onto it. Proof in this repo:
`App.xaml`'s implicit `primitives:TabViewListView` style sets only
`ItemContainerTransitions`, and `ColorButtonStyle` is applied by key to the
colour-picker buttons - neither sets a `Template` and both render. Do not "fix"
a missing-template theory without checking this first.

**`TabView.TabItems` holds live `TabViewItem` elements, not data.**
`TabManagement.cpp` inserts them directly. Consequences:
- Re-templating the `TabView` builds a new list, and elements that still have a
  parent never arrive in it - the strip empties and stays empty.
- Neither `Clear()` nor a following `UpdateLayout()` unparents them. The panel
  still holding them belongs to a template that no longer exists, so nothing
  will ever release it on its own; remove the child from its parent `Panel`'s
  `Children` explicitly.
- Do not re-template at all. This is settled: `TerminalPage::_SetTabStripOrientation`
  flips `ItemsStackPanel::Orientation` on the panel `ItemsControl::ItemsPanelRoot()`
  returns, which is one DependencyProperty on an object that already exists, so
  no container is regenerated and `TabItems` is never touched. Five attempts to
  make the swap survive all failed; the sixth deleted it.
- What the stock template forces, once you stop replacing it: `TabContainerGrid`
  is four **columns** (`LeftContentColumn | TabColumn | AddButtonColumn |
  RightContentColumn`) and the footer's is the `*` one, so in a narrow strip the
  footer sits right of the tabs and eats the width. Do not rewrite those
  `ColumnDefinition`s - MUX's compiled `UpdateTabWidths` holds references to all
  four and writes to them. Borrow the content out into a grid you own instead
  (`TabStripFooter(nullptr)` first - one parent per element), and give the list
  an explicit `Width` so the `Auto` column measures to the strip.

**You cannot read MUX's stock templates here.** Builds are CI-only and the local
`packages\` tree is deleted, so `microsoft.ui.xaml\*\Generic.xaml` is not on disk
and is not in the NuGet cache either. Work from template *part names* via
`GetTemplateChild` and from the projection headers below, not from the markup.

**`GetTotalNonClientExclusiveSize().height` includes the titlebar** for
`NonClientIslandWindow`. Using it as a window height overhangs the work area by
a whole titlebar, which is how a docked window ended up on top of the taskbar.
For anything that should sit inside the work area, add only the invisible resize
border - the same thickness on every side, already halved elsewhere to compute
`left`.

**A `SettingsCard` cannot be invoked over UI Automation, so it cannot be clicked
by script.** `SettingsCardAutomationPeer` derives from `ButtonBaseAutomationPeerT`,
which supplies no `IInvokeProvider`, and `ButtonBase`'s entire public surface is
`ClickMode`, `IsPointerOver`, `IsPressed`, `Command`, `CommandParameter` and
`Click` as add/remove only - there is no way to raise `Click` from outside. Every
card in the editor is wired to `Click`. To drive one, take its bounding rectangle
from `Get-UiaSnapshot.ps1` and click the centre with `AgentDriver.exe`, honouring
the idle rules in the global `CLAUDE.md`.

## Check a WinRT API before spending a build on it

The projected headers under `src/cascadia/TerminalApp/*/Generated Files/winrt/impl/`
are checked in by nobody and deleted by nothing, and they are the authority on
what a type actually exposes. Reading them turns "does this API exist, and is it
settable?" from a 40-minute CI question into a grep. This is how the tab-strip
rework was de-risked before a single build:

```bash
g="src/cascadia/TerminalApp/dll/Generated Files/winrt/impl/Windows.UI.Xaml.Controls.0.h"
grep -n "ItemsPanelRoot" "$g"                       # -> on IItemsControl2, public getter
awk '/struct consume_.*IItemsStackPanel\b/,/^    };/' "$g" | grep Orientation
                                                    # -> getter AND setter: the flip is legal
```

Two things to read off them, both of which decided a design this session:

- **A property with only a `[[nodiscard]] auto Foo() const;` and no
  `auto Foo(T const&) const;` is read-only.** That is how `ButtonBase` was shown
  to have no way to raise `Click`, which killed an entire planned fix.
- **Which interface a member lives on** tells you what to `try_as` to. `consume_*`
  struct names map one-to-one onto the interfaces.

If the headers are absent (a fresh clone that has never built), the same answers
are in the Windows SDK metadata - but do not guess, and do not "just try it" when
trying it costs a CI cycle.

## Every crash leaves a check

The rule is in `AGENTS.md`. This is which check there is for which crash. Rule names without a file are
rules of `tools/Check-CrashShapes.mjs`; `--list` prints them with the commits they come from.

| What went wrong | What catches it now |
|---|---|
| A list that is null, where code loops over it | `null-list`, `null-returned-list` |
| A string, enum label or argument name that no `.resw` has | `Check-SettingsModelConsistency.ps1` for the settings, `missing-string` for the rest |
| A style, brush or template key that nothing defines | `Check-XamlResourceKeys.ps1` in markup, `code-resource-key` in C++ |
| A theme brush of the own page inside a `DataTemplate` | `template-theme-key` |
| An `x:Uid` resource for a property the control doesn't have | `uid-property` |
| A setter that announces the selection it was just given | `self-announcing-setter` |
| A getter that throws while XAML reads it | `throwing-getter` |
| A plain vector as `ItemsSource` | `unbindable-items` |
| An element or object of another kind than the code assumes | `expander-items`, `heading-cast`, `cast-to-bare-class` |
| A tooltip set on a link in a text that isn't shown yet | `tooltip-on-link` |
| An exception in a coroutine that nobody catches | `uncaught-coroutine` |
| An object, a parameter or a list that is gone after a `co_await` | `unheld-this`, `awaited-reference`, `awaiting-loop` |
| Text so long that XAML can't measure it | `FilePreviewTests` |
| A pane that is read before it was drawn | `ControlCoreTests` |
| A promotion that stops half way | `Test-SlotPromotion.ps1` |
| Closing: a callback or timer that outlives its page, an element taken down inside its own click | the running app only: `tools/input-check` |
| Live elements moved or given another template; a style that loses its template; a list that is reset under a page being closed | the running app only: `tools/input-check` |
| No window at start | the running app only: `tools/input-check`, and `_armNoWindowWatchdog` ends such a process |

"The running app only" means that no reading of the code finds these. It doesn't mean that the crash
check already does: look for the step, and add it if it isn't there.

### Adding the next one

1. Copy a rule in `tools/Check-CrashShapes.mjs`. Put the code that crashed into `broken` and the fix
   into `good`: every run starts by telling the two apart, so the rule can't go blind unnoticed.
2. Run it over the source from before the fix, and see it name the lines that the fix changed:
   ```bash
   mkdir old && git archive <fix>^ src/cascadia | tar -x -C old
   node tools/Check-CrashShapes.mjs --root=old/src/cascadia <rule>
   ```
3. Run it over today's code. What it finds there is the same crash waiting, or a reason to make the rule
   narrower. A single place that is right goes into `allow`, with why.
4. Look at the number of places it prints. A rule that looks at nothing fails, and one that looks at three
   when you expected fifty is half blind.

**A gate only covers the shapes it was taught.** On 2026-09-09 the enum labels were checked, and Settings
still died on one: the check knew `INITIALIZE_BINDABLE_ENUM_SETTING`, and the Actions editor calls
`_InitializeEnumListAndValue` itself. So whoever adds a new way of doing an old thing teaches the gate too.

### Where a failure can be made harmless

A missing label for one dropdown value shouldn't end a window, so `LocalizedNameForEnumName` falls back to
the name of the enum. Do that for a **leaf**: one label, one icon, one optional pane. Never for something
structural, because then the bug is still there and nobody sees it. It doesn't help with the worst ones
either: a half-expanded template fails on the next measure, with none of our frames on the stack.

## Checks that cost seconds and save a round trip

All of them run in `fast-tests.yml`. Run these before pushing:

```powershell
node .\tools\Check-CrashShapes.mjs
.\tools\Check-SettingsModelConsistency.ps1   # also a setting that is missing in the .idl or the schema
.\tools\Check-XamlResourceKeys.ps1
.\tools\Check-XamlComments.ps1
```

For a new settings card, also run the index generator into a scratch folder, and look for the card's uid
in the output. An entry with an empty `ElementName` means that search lands on the page and never scrolls
to the setting: the card has no `x:Name`.

```powershell
.\tools\GenerateSettingsIndex.ps1 -SourceDir .\src\cascadia\TerminalSettingsEditor -OutputDir <scratch>
```

And parse what you edited:

```powershell
Get-Content .\src\cascadia\TerminalSettingsModel\defaults.json -Raw | ConvertFrom-Json
[xml](Get-Content .\src\cascadia\TerminalSettingsEditor\Resources\en-US\Resources.resw -Raw)
py -3 -c "import yaml; yaml.safe_load(open('.github/workflows/build.yml',encoding='utf-8'))"
```

## Slot rules that apply while debugging

`mult` is the only slot to launch, attach to, or kill. Identify by executable
path (`C:\TerminalSlots\test\...`) - every Terminal built from this repo shares
the process name, including the one the session is running in. See the repo
`AGENTS.md`; nothing here overrides it.

Killing cdb while it is attached takes the debuggee with it. Use `.detach` if
the window needs to survive the capture.
