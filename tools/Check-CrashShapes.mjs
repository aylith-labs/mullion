// Finds code that has the shape of a crash this repo already had, or was about to have.
//
//   node tools/Check-CrashShapes.mjs                     every rule, over src/cascadia
//   node tools/Check-CrashShapes.mjs null-list           only this rule
//   node tools/Check-CrashShapes.mjs --list              what each rule is for
//   node tools/Check-CrashShapes.mjs --root=<folder>     over another src/cascadia, such as an older one
//
// A crash here takes every window and every program in them along, and nearly all of them compiled,
// packaged and passed the tests first. Each rule below is one way that happens: `past` is the commit
// that fixed it, or says that it was found by reading; `broken` is the code as it was. Before it looks at the real code, a run puts every rule
// to its own `broken` and `good`, so a rule that stopped biting fails here and not in the field. A rule
// that finds nothing to look at fails too.
//
// To add one: copy a rule, put the code that crashed into `broken` and the fix into `good`, and let
// `check` report every place it looked at (see()) and every one that is wrong (bad()). Keep it narrow.
// A rule people learn to silence is worth nothing.
//
// `allow` is for a place that looks wrong and is right: what the report says for it, and why. It counts:
// a second such place in the same file is reported, and then the entry says "(2 places)". An entry that
// matches nothing any more fails as well, so that the list can't outlive the code.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

// ---- reading C++ and XAML ----

const blank = text => text.split('\n').map(line => ' '.repeat(line.length)).join('\n');
const escape = text => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

// Comments become spaces, so that lines and columns stay what they were.
const withoutComments = text => text.replace(
    /R"(\w*)\([\s\S]*?\)\1"|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])'|\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,
    match => (match.startsWith('/') ? blank(match) : match));

const lineOf = (text, index) => text.slice(0, index).split('\n').length;

// From just behind an opening brace to its closing one.
function bodyFrom(text, start) {
    let depth = 1;
    let i = start;
    for (; i < text.length && depth; i++) {
        if (text[i] === '{') depth++;
        else if (text[i] === '}') depth--;
    }
    return text.slice(start, i - 1);
}

function parameters(text) {
    const all = [];
    let depth = 0;
    let current = '';
    for (const ch of text) {
        if ('<([{'.includes(ch)) depth++;
        if ('>)]}'.includes(ch)) depth--;
        if (ch === ',' && depth === 0) {
            all.push(current.trim());
            current = '';
        }
        else current += ch;
    }
    if (current.trim()) all.push(current.trim());
    return all;
}

// The files of one tree: src/cascadia, or the few lines of an example.
class Tree {
    constructor(files) {
        this.raw = files;
        this.cache = new Map();
    }

    static read(root) {
        const skip = /^(Generated Files|obj|bin|packages|UnitTests.*|ut_.*|LocalTests.*|WindowsTerminal_UIATests)$/;
        const files = new Map();
        const walk = folder => {
            for (const entry of fs.readdirSync(folder, { withFileTypes: true })) {
                const full = path.join(folder, entry.name);
                if (entry.isDirectory()) {
                    if (!skip.test(entry.name)) walk(full);
                }
                else if (/\.(cpp|h|idl|xaml|resw)$/.test(entry.name) && (!entry.name.endsWith('.resw') || /en-US/.test(folder))) {
                    files.set(path.relative(root, full).replace(/\\/g, '/'), fs.readFileSync(full, 'utf8').replace(/\r/g, ''));
                }
            }
        };
        walk(root);
        return new Tree(files);
    }

    once(key, make) {
        if (!this.cache.has(key)) this.cache.set(key, make());
        return this.cache.get(key);
    }

    some(extension) {
        return this.once(extension, () => [...this.raw].filter(([name]) => extension.test(name)).map(([name, text]) => ({
            name,
            text: /\.(xaml|resw)$/.test(name) ? text.replace(/<!--[\s\S]*?-->/g, blank) : withoutComments(text),
        })));
    }

    get code() { return this.some(/\.(cpp|h)$/); }
    get idl() { return this.some(/\.idl$/); }
    get xaml() { return this.some(/\.xaml$/); }
    get resw() { return this.some(/\.resw$/); }

    // Every function that gives back something only a coroutine gives back, and has a co_await.
    get coroutines() {
        return this.once('coroutines', () => this.code.flatMap(({ name, text }) => {
            const found = [];
            const start = /\b((?:winrt::)?(?:\w+::)*(?:safe_void_coroutine|fire_and_forget|IAsyncAction|IAsyncOperation<[^;{}()]*>))\s+(?:(\w+)::)?(\w+)\s*\(([^;{}]*?)\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?(try\s*)?\{/g;
            for (const match of text.matchAll(start)) {
                // Words in a text are no code.
                const body = bodyFrom(text, match.index + match[0].length).replace(/"(?:\\.|[^"\\\n])*"/g, one => `"${one.slice(1, -1).replace(/./g, ' ')}"`);
                const wait = body.search(/\bco_await\b/);
                if (wait < 0) continue;
                found.push({ file: name, line: lineOf(text, match.index), type: match[1], owner: match[2] ?? '', method: match[3], parameters: parameters(match[4]), guarded: !!match[5], body, before: body.slice(0, wait), after: body.slice(body.indexOf(';', wait)) });
            }
            return found;
        }));
    }

    // The properties that XAML reads or writes: last name of every {x:Bind} path, with the attribute it is for.
    get bindings() {
        return this.once('bindings', () => this.xaml.flatMap(({ name, text }) =>
            [...text.matchAll(/([\w.]+)="\{x:Bind\s+([\w.]+)([^}"]*)\}"/g)].map(match => ({
                file: name, line: lineOf(text, match.index), attribute: match[1], property: match[2].split('.').pop(), twoWay: /Mode=TwoWay/.test(match[3]),
            }))));
    }

    get strings() {
        return this.once('strings', () => {
            const keys = new Map();
            for (const { name, text } of this.resw) {
                keys.set(name.split('/')[0], new Set([...text.matchAll(/<data name="([^"]+)"/g)].map(match => match[1])));
            }
            return keys;
        });
    }
}

// ---- the rules ----

const listType = /\bI(?:Observable)?(?:Vector|Map)(?:View)?</;
const makesList = /single_threaded_|Make\w+\(/;

const rules = [
    {
        name: 'null-list',
        what: 'a list of the settings that may be null is used without asking',
        past: 'found by reading: a multipleActions without "actions", a folder of the new tab menu without "entries"',
        fix: 'Give the property an empty list as its default, or check the list first.',
        allow: {
            'TerminalSettingsEditor/ProfileViewModel.cpp _profile.BellSound() (2 places)': '_PrepareModelForBellSoundModification just made it',
            'TerminalApp/HyperlinkPreviewService.cpp kind.Groups()': 'ParseLinkKind and FromTable, which make every kind, always give it a list',
            'TerminalApp/LinkCardService.cpp known.Groups()': 'as above',
            'TerminalSettingsEditor/LinkCardSample.h kind.Groups() (2 places)': 'as above',
            'WindowsTerminal/WindowEmperor.cpp layout.TabLayout()': 'GetWindowLayout gives back no layout at all rather than one without tabs',
        },
        check(tree, see, bad) {
            const nullable = new Set();
            for (const { name, text } of tree.code.filter(file => /^TerminalSettingsModel\/.*\.h$/.test(file.name))) {
                for (const match of text.matchAll(/^[ \t]*(?:WINRT_PROPERTY|X)\((.*)\)[ \t;\\]*$/gm)) {
                    const [type, property, ...rest] = parameters(match[1]);
                    if (!listType.test(type) || makesList.test(rest.join())) continue;
                    // The manifests fill in what the file left out as they are read.
                    const source = tree.code.find(file => file.name === name.replace(/\.h$/, '.cpp'))?.text ?? '';
                    if (new RegExp(`if \\(!\\w+->_${property}\\)|^\\s*manifest->_${property} = .*single_threaded`, 'm').test(source)) continue;
                    nullable.add(property);
                }
            }
            if (!nullable.size) return;
            const names = [...nullable].join('|');
            const mentioned = new RegExp(`\\b(?:${names})\\(\\)`);
            const use = new RegExp(`((?:\\w+(?:\\(\\))?(?:\\.|->))+(?:${names})\\(\\))(?=\\)?\\s*([.)]?)\\s*(\\w*))`, 'g');
            for (const { name, text } of tree.code) {
                const lines = text.split('\n');
                lines.forEach((line, i) => {
                    if (!mentioned.test(line)) return;
                    const stored = /\bauto&?\s+(\w+)\s*(?:=|\{)\s*([^;]*?)\s*\}?;/.exec(line);
                    for (const match of line.matchAll(use)) {
                        const expression = match[1];
                        // Something else with the same name: only a member of the settings model counts.
                        if (/^(?:preview|section|_preview|tab|option|form)\b|(?:VM|ViewModel)\b/.test(expression)) continue;
                        const loops = new RegExp(`for\\s*\\([^;]*:\\s*${escape(expression)}\\s*\\)`).test(line);
                        const calls = line.slice(match.index + expression.length).startsWith('.');
                        // The function up to here.
                        let first = i;
                        while (first > 0 && !/^\s{0,4}\}/.test(lines[first - 1])) first--;
                        const before = [...lines.slice(first, i), line.slice(0, match.index)].join('\n');
                        const asked = what => new RegExp(`!\\s*${escape(what)}(?![.\\w(])|(?<![\\w.>])${escape(what)}\\s*(?:&&|\\|\\||\\?|[!=]=|\\)\\s*(?:\\n\\s*\\{|[^;:]))|if\\s*\\([^;\\n]*\\b${escape(what)}\\s*[)}]`);
                        const prefix = expression.slice(0, -2);
                        if (loops || calls) {
                            see();
                            if (asked(expression).test(before) || new RegExp(`${escape(prefix)}\\([^)]`).test(before)) continue;
                            bad(name, i + 1, expression);
                        }
                        else if (stored && stored[2] === expression) {
                            const rest = [line.slice(stored.index + stored[0].length)];
                            for (let j = i + 1; j < lines.length && !/^\s{0,4}\}/.test(lines[j]); j++) rest.push(lines[j]);
                            const used = new RegExp(`:\\s*${stored[1]}\\s*\\)|(?<![\\w.>])${stored[1]}\\.\\w`);
                            const at = rest.findIndex(one => used.test(one));
                            if (at < 0) continue;
                            see();
                            // if (const auto lines = ...; lines && ...)
                            if (/^\s*(?:else\s+)?if\s*\(/.test(line) && new RegExp(`^\\s*${stored[1]}\\b`).test(rest[0])) continue;
                            if (!new RegExp(`(?:if|while)\\s*\\([^\\n]*\\b${stored[1]}\\b|[!?]\\s*${stored[1]}\\b|\\b${stored[1]}\\s*(?:\\?|&&|\\|\\||[!=]=)`).test(rest.slice(0, at + 1).join('\n'))) bad(name, i + 1 + at, expression);
                        }
                    }
                });
            }
        },
        broken: {
            'TerminalSettingsModel/ActionArgs.h': 'WINRT_PROPERTY(IVector<ActionAndArgs>, Actions);',
            'TerminalApp/A.cpp': 'void A()\n{\n    if (const auto& realArgs = args.try_as<MultipleActionsArgs>())\n    {\n        for (const auto& action : realArgs.Actions())\n        {\n        }\n    }\n}\n',
            'TerminalApp/B.cpp': 'void B()\n{\n    const auto all = realArgs.Actions();\n    for (const auto& action : all)\n    {\n    }\n}\n',
        },
        good: {
            'TerminalSettingsModel/ActionArgs.h': 'WINRT_PROPERTY(IVector<ActionAndArgs>, Actions);\nWINRT_PROPERTY(IVector<Entry>, RawEntries, winrt::single_threaded_vector<Entry>());',
            'TerminalApp/A.cpp': 'void A()\n{\n    if (const auto& realArgs = args.try_as<MultipleActionsArgs>(); realArgs && realArgs.Actions())\n    {\n        for (const auto& action : realArgs.Actions())\n        {\n        }\n    }\n    for (const auto& entry : folder.RawEntries())\n    {\n    }\n}\n',
        },
    },
    {
        name: 'null-returned-list',
        what: 'a function that gives back a list gives back null',
        past: 'f7fb8aad1: GetArgDescriptors, and Settings looped over it as it opened',
        fix: 'Return an empty list. If null really says something else than empty, have every caller check and allow it here.',
        allow: {
            'TerminalApp/TerminalWindow.cpp _contentStringToActions': 'only when it can\'t read what this app wrote itself to move a tab; then there is no tab to show either',
            'TerminalControl/HwndTerminal.cpp HyperlinkTooltipRules': 'the control without the app around it; _matchHyperlinkRules checks',
            'TerminalSettingsEditor/ActionsViewModel.cpp _toHighlightRuns': 'null is "nothing matched"; HighlightedText checks',
            'TerminalSettingsEditor/Utils.cpp SplitList': 'null takes the key out of settings.json, and the readers of those settings check',
            'TerminalSettingsModel/ApplicationState.cpp AllPersistedWorkspaces': 'three callers, and all of them check',
            'TerminalSettingsModel/Command.cpp ParsePowerShellMenuComplete': 'null is "no menu"; _OpenSuggestions checks',
        },
        check(tree, see, bad) {
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/^[ \t]*(?:static |inline )*((?:winrt::)?(?:\w+::)*I(?:Observable)?(?:Vector|Map)(?:View)?<[^;{}()]*>)\s+(?:\w+::)?(\w+)\s*\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?\{/gm)) {
                    see();
                    const body = bodyFrom(text, match.index + match[0].length);
                    if (/\breturn\s*(?:nullptr|\{\s*(?:nullptr)?\s*\})\s*;/.test(body)) bad(name, lineOf(text, match.index), match[2]);
                }
            }
        },
        broken: { 'TerminalSettingsModel/A.h': '        IVectorView<Model::ArgDescriptor> GetArgDescriptors()\n        {\n            return nullptr;\n        }\n' },
        good: { 'TerminalSettingsModel/A.h': '        IVectorView<Model::ArgDescriptor> GetArgDescriptors()\n        {\n            return winrt::single_threaded_vector<Model::ArgDescriptor>().GetView();\n        }\n' },
    },
    {
        name: 'missing-string',
        what: 'code asks for a string that is in no resource file',
        past: 'ae7e5bde7, 0cc816137: the lookup of a missing key is an access violation',
        fix: 'Add the key to Resources/en-US/Resources.resw of the project. tools/Check-SettingsModelConsistency.ps1 covers the two settings projects.',
        check(tree, see, bad) {
            // Whose strings each folder reads. `inc` is compiled into both of these.
            const owners = { TerminalApp: ['TerminalApp'], TerminalControl: ['TerminalControl'], TerminalConnection: ['TerminalConnection'], UIHelpers: ['UIHelpers'], WindowsTerminal: ['TerminalApp'], inc: ['TerminalApp', 'TerminalSettingsEditor'] };
            for (const { name, text } of tree.code) {
                for (const owner of owners[name.split('/')[0]] ?? []) {
                    const keys = tree.strings.get(owner);
                    for (const match of text.matchAll(/\b(?:RS_|RS_A|RS_fmt|USES_RESOURCE|GetLibraryResourceString)\(\s*L"([^"]+)"/g)) {
                        see();
                        if (!keys?.has(match[1]) && !keys?.has(match[1].replace(/\//g, '.'))) bad(name, lineOf(text, match.index), `${match[1]} (${owner})`);
                    }
                }
            }
        },
        broken: {
            'TerminalApp/Resources/en-US/Resources.resw': '<data name="NoticeError"><value>Error</value></data>',
            'TerminalApp/A.cpp': 'title = RS_(L"NoticeWarning");',
        },
        good: {
            'TerminalApp/Resources/en-US/Resources.resw': '<data name="NoticeError"><value>Error</value></data><data name="Box.Text"><value>x</value></data>',
            'TerminalApp/A.cpp': 'title = RS_(L"NoticeError"); text = RS_(L"Box/Text");',
        },
    },
    {
        name: 'code-resource-key',
        what: 'code looks up a style or template that no XAML defines',
        past: 'd4ba5553d and ed09028b8 were this in markup, which tools/Check-XamlResourceKeys.ps1 covers',
        fix: 'Define the key, or use TryLookup and handle null.',
        check(tree, see, bad) {
            const defined = new Set();
            // OutsideControlParts.h has its dictionary as a string.
            for (const { text } of [...tree.xaml, ...tree.code]) {
                for (const match of text.matchAll(/x:(?:Key|Name)="([^"]+)"/g)) defined.add(match[1]);
            }
            const look = (name, text, index, key) => {
                see();
                if (!defined.has(key)) bad(name, lineOf(text, index), key);
            };
            const helpers = new Map();
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/(?<!Theme)\bLookup\((?:winrt::)?box_value\(L"(\w+)"\)\)/g)) look(name, text, match.index, match[1]);
                // Style(key) { return Resources().Lookup(key) }: then it's the callers that name the keys.
                for (const match of text.matchAll(/\b(\w+)\(const std::wstring_view (\w+)\)[^{;]*\{\s*return [^;]*(?<!Try)Lookup\((?:winrt::)?box_value\((?:winrt::)?hstring\{ \2 \}\)\)/g)) helpers.set(match[1], name.replace(/\.\w+$/, '').split('.')[0]);
            }
            for (const [helper, family] of helpers) {
                for (const { name, text } of tree.code.filter(file => file.name.startsWith(family))) {
                    for (const match of text.matchAll(new RegExp(`\\b${helper}\\(L"(\\w+)"\\)`, 'g'))) look(name, text, match.index, match[1]);
                }
            }
        },
        broken: {
            'TerminalApp/A.xaml': '<Style x:Key="PillStyle" />',
            'TerminalApp/A.cpp': 'pill.Style(Resources().Lookup(winrt::box_value(L"PipeCountPillStyle")).as<WUX::Style>());',
        },
        good: {
            'TerminalApp/A.xaml': '<Style x:Key="PipeCountPillStyle" />',
            'TerminalApp/A.cpp': 'pill.Style(Resources().Lookup(winrt::box_value(L"PipeCountPillStyle")).as<WUX::Style>());',
        },
    },
    {
        name: 'uid-property',
        what: 'a resource of an x:Uid sets a property that the control doesn\'t have',
        past: '403fccd9f: Button has no Text, and the page died as it loaded',
        fix: 'Name the property the control has (.Content for a button). If it does have this one, add it to `has` in this rule.',
        check(tree, see, bad) {
            const has = {
                Text: 'TextBlock Run TextBox MenuFlyoutItem MenuFlyoutSubItem ToggleMenuFlyoutItem RadioMenuFlyoutItem AutoSuggestBox',
                Content: 'Button HyperlinkButton RepeatButton ToggleButton CheckBox RadioButton ComboBoxItem ListViewItem ContentControl ContentDialog ToolTip DropDownButton SplitButton ToggleSplitButton NavigationViewItem NavigationViewItemHeader TeachingTip InfoBar SettingsCard SettingsExpander',
                Header: 'TextBox PasswordBox ComboBox AutoSuggestBox ToggleSwitch Slider NumberBox PivotItem Expander RadioButtons SettingsCard SettingsExpander',
                Description: 'SettingsCard SettingsExpander TextBox PasswordBox ComboBox AutoSuggestBox NumberBox',
                HelpText: 'SettingsCard SettingsExpander',
                PlaceholderText: 'TextBox PasswordBox ComboBox AutoSuggestBox NumberBox',
                OnContent: 'ToggleSwitch',
                OffContent: 'ToggleSwitch',
                Title: 'ContentDialog TeachingTip InfoBar',
                Subtitle: 'TeachingTip',
                Message: 'InfoBar',
                Label: 'AppBarButton AppBarToggleButton',
                PrimaryButtonText: 'ContentDialog',
                SecondaryButtonText: 'ContentDialog',
                CloseButtonText: 'ContentDialog',
                ActionButtonContent: 'TeachingTip',
                CloseButtonContent: 'TeachingTip',
                NavigateUri: 'Hyperlink HyperlinkButton',
                NullColorButtonLabel: 'NullableColorPicker',
                Value: 'Setter',
            };
            const properties = new Map();
            for (const [project, keys] of tree.strings) {
                for (const key of keys) {
                    const dot = key.indexOf('.');
                    if (dot < 0) continue;
                    const uid = `${project}/${key.slice(0, dot)}`;
                    properties.set(uid, [...(properties.get(uid) ?? []), key.slice(dot + 1)]);
                }
            }
            for (const { name, text } of tree.xaml) {
                for (const match of text.matchAll(/<(?:\w+:)?(\w+)\s[^<]*?x:Uid="([^"]+)"/g)) {
                    for (const property of properties.get(`${name.split('/')[0]}/${match[2]}`) ?? []) {
                        see();
                        // An attached one: [using:Windows.UI.Xaml.Automation]AutomationProperties.Name
                        if (property.includes('.')) continue;
                        if (!has[property]?.split(' ').includes(match[1])) bad(name, lineOf(text, match.index), `${match[1]}.${property} (${match[2]})`);
                    }
                }
            }
        },
        broken: {
            'TerminalSettingsEditor/Resources/en-US/Resources.resw': '<data name="ExpandAll.Text"><value>Expand all</value></data>',
            'TerminalSettingsEditor/LinkTooltip.xaml': '<Button x:Uid="ExpandAll" Click="ExpandAll_Click" />',
        },
        good: {
            'TerminalSettingsEditor/Resources/en-US/Resources.resw': '<data name="ExpandAll.Content"><value>Expand all</value></data>',
            'TerminalSettingsEditor/LinkTooltip.xaml': '<Button x:Uid="ExpandAll" Click="ExpandAll_Click" />',
        },
    },
    {
        name: 'self-announcing-setter',
        what: 'the setter behind a two-way bound selection announces its own property, whatever it is set to',
        past: '26da80423, 6c246b9d2: the binding reads, sets and is announced again until the stack is gone',
        fix: 'Announce only the other properties. Or return first when the value is the one it has.',
        check(tree, see, bad) {
            // A number, a switch or a text stops by itself once the value is the same. A selected item doesn't:
            // the getter boxes a new one each time.
            const bound = new Set(tree.bindings.filter(one => one.twoWay && /^Selected(?:Item|Index|Value)$/.test(one.attribute)).map(one => one.property));
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/\bvoid\s+(?:\w+::)?(\w+)\(([^()]+)\)\s*(?:noexcept\s*)?\{/g)) {
                    if (!bound.has(match[1])) continue;
                    see();
                    const body = bodyFrom(text, match.index + match[0].length);
                    const announces = new RegExp(`\\b_(?:Notify|Raise)\\w*\\([^;]*L"${match[1]}"`).exec(body);
                    if (announces && !/[!=]=/.test(body.slice(0, announces.index))) bad(name, lineOf(text, match.index), match[1]);
                }
            }
        },
        broken: {
            'TerminalSettingsEditor/A.xaml': '<ComboBox SelectedItem="{x:Bind ViewModel.CurrentClickGesture, Mode=TwoWay}" />',
            'TerminalSettingsEditor/A.cpp': 'void A::CurrentClickGesture(const IInspectable& value)\n{\n    if (const auto entry = value.try_as<EnumEntry>())\n    {\n        _settings.Gesture(entry.Value());\n        _NotifyChanges(L"CurrentClickGesture");\n    }\n}\n',
        },
        good: {
            'TerminalSettingsEditor/A.xaml': '<ComboBox SelectedItem="{x:Bind ViewModel.CurrentClickGesture, Mode=TwoWay}" SelectedIndex="{x:Bind ViewModel.Day, Mode=TwoWay}" />',
            'TerminalSettingsEditor/A.cpp': 'void A::CurrentClickGesture(const IInspectable& value)\n{\n    _settings.Gesture(value);\n    _NotifyChanges(L"HasGesture");\n}\nvoid A::Day(int32_t value)\n{\n    if (_day == value)\n    {\n        return;\n    }\n    _day = value;\n    _NotifyChanges(L"Day");\n}\n',
        },
    },
    {
        name: 'throwing-getter',
        what: 'a property that XAML reads looks up a key without asking whether it is there',
        past: 'b2d9e400e, 22ae6477c, 39353c867: a throw while XAML draws a row is a fail-fast',
        fix: 'HasKey or TryLookup first, and give back null for what is missing.',
        allow: {
            'TerminalSettingsEditor/LaunchViewModel.cpp CurrentLaunchMode': 'upstream\'s: settings.json can only hold the five modes, and the map has all five',
        },
        check(tree, see, bad) {
            const bound = new Set(tree.bindings.map(one => one.property));
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/^[ \t]*[\w:<>,& ]+?[\s&](?:\w+::)?((?:\w|##)+)\(\)[\s\\]*(?:const[\s\\]*)?(?:noexcept[\s\\]*)?\{/gm)) {
                    // Current##name(): a macro that writes the getters of a whole page.
                    if (!bound.has(match[1]) && !match[1].includes('##')) continue;
                    see();
                    const body = bodyFrom(text, match.index + match[0].length);
                    const lookup = body.search(/[.>]Lookup\(/);
                    if (lookup >= 0 && !/\b(?:HasKey|TryLookup)\(|^\s*try\b/.test(body.slice(0, lookup))) bad(name, lineOf(text, match.index), match[1]);
                }
            }
        },
        broken: {
            'TerminalSettingsEditor/A.xaml': '<ComboBox SelectedItem="{x:Bind ViewModel.CurrentActionPlacement, Mode=TwoWay}" />',
            'TerminalSettingsEditor/A.cpp': '    IInspectable A::CurrentActionPlacement() const\n    {\n        return _ActionPlacementMap.Lookup(_settings.HyperlinkActionPlacement());\n    }\n',
            'TerminalSettingsEditor/B.cpp': '#define GETSET_BINDABLE_ENUM_SETTING(name, setting) \\\n    IInspectable Current##name()     \\\n    {     \\\n        return box_value(_##name##Map.Lookup(setting()));     \\\n    }\n',
        },
        good: {
            'TerminalSettingsEditor/A.xaml': '<ComboBox SelectedItem="{x:Bind ViewModel.CurrentActionPlacement, Mode=TwoWay}" />',
            'TerminalSettingsEditor/A.cpp': '    IInspectable A::CurrentActionPlacement() const\n    {\n        return _map.HasKey(key) ? _map.Lookup(key) : nullptr;\n    }\n',
        },
    },
    {
        name: 'unbindable-items',
        what: 'ItemsSource gets a list that XAML can\'t read',
        past: '76fc69361: every hover of a link ended the app',
        fix: 'Use single_threaded_observable_vector. XAML reads that one, and not a plain vector of our own types.',
        allow: {
            'TerminalApp/TerminalPage.h _Entries': 'the windows to offer in a menu; the list with the same name in the activity pane is another one',
            'TerminalSettingsEditor/Extensions.h _profilesModified': 'the page binds to the view of the same name on ExtensionsViewModel, which is observable',
            'TerminalSettingsEditor/Extensions.h _profilesAdded': 'as above',
            'TerminalSettingsEditor/Extensions.h _colorSchemesAdded': 'as above',
        },
        check(tree, see, bad) {
            const plain = /\bsingle_threaded_vector(?:_view)?\b/;
            const declared = new Map();
            for (const { text } of tree.idl) {
                for (const match of text.matchAll(/\b((?:\w+\.)*I(?:Observable)?(?:Vector|Map)(?:View)?)<[^;{}]*?>\s+(\w+)\s*[{;(]/g)) declared.set(match[2], [...(declared.get(match[2]) ?? []), match[1]]);
            }
            const made = (text, member) => new RegExp(`(?<![\\w.])${member}\\s*(?:=|\\{|\\()\\s*(?:winrt::)?single_threaded_vector\\b`).exec(text);
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/\.ItemsSource\(([^;]*)\);/g)) {
                    see();
                    const given = match[1].trim();
                    const called = /(?:\.|->)(\w+)\(\)$/.exec(given)?.[1];
                    const plainInIdl = called && declared.has(called) && declared.get(called).every(type => !/Observable/.test(type));
                    if (plain.test(given) || plainInIdl || (/^\w+$/.test(given) && made(text, given))) bad(name, lineOf(text, match.index), given);
                }
            }
            for (const [project, property] of new Map(tree.bindings.filter(one => one.attribute === 'ItemsSource').map(one => [`${one.file.split('/')[0]}/${one.property}`, [one.file.split('/')[0], one.property]])).values()) {
                for (const { name, text } of tree.code.filter(file => file.name.startsWith(`${project}/`) && file.text.includes(`${property}()`))) {
                    for (const [, member] of text.matchAll(new RegExp(`\\b${property}\\(\\)[^;{}]*\\{\\s*return (_\\w+)`, 'g'))) for (const { name: other, text: source } of tree.code.filter(file => file.name.replace(/\.\w+$/, '') === name.replace(/\.\w+$/, ''))) {
                        see();
                        const match = made(source, member);
                        if (match) bad(other, lineOf(source, match.index), member);
                    }
                }
            }
        },
        broken: {
            'TerminalControl/A.idl': 'Windows.Foundation.Collections.IVector<HyperlinkPreviewField> Fields { get; };',
            'TerminalControl/A.cpp': 'void A()\n{\n    Actions().ItemsSource(winrt::single_threaded_vector<Control::HyperlinkTooltipAction>(std::move(actions)));\n}\n',
            'TerminalControl/B.cpp': 'void B()\n{\n    PreviewFields().ItemsSource(preview.Fields());\n}\n',
        },
        good: {
            'TerminalControl/A.cpp': 'void A()\n{\n    auto actions = winrt::single_threaded_observable_vector<IInspectable>();\n    Actions().ItemsSource(actions);\n}\n',
        },
    },
    {
        name: 'template-theme-key',
        what: 'a DataTemplate uses a theme resource from the dictionary of its own file',
        past: '695b1a368: a list that makes its rows as needed can\'t see it, and fails to load the template',
        fix: 'Use a system brush, or put the key into App.xaml.',
        check(tree, see, bad) {
            for (const { name, text } of tree.xaml) {
                if (/<Application\b/.test(text)) continue;
                const own = new Set([...text.matchAll(/<ResourceDictionary\.ThemeDictionaries>([\s\S]*?)<\/ResourceDictionary\.ThemeDictionaries>/g)].flatMap(match => [...match[1].matchAll(/x:Key="([^"]+)"/g)].map(key => key[1])));
                for (const template of text.matchAll(/<DataTemplate\b[\s\S]*?<\/DataTemplate>/g)) {
                    for (const match of template[0].matchAll(/\{ThemeResource (\w+)\}/g)) {
                        see();
                        if (own.has(match[1])) bad(name, lineOf(text, template.index + match.index), match[1]);
                    }
                }
            }
        },
        broken: { 'TerminalApp/A.xaml': '<ResourceDictionary.ThemeDictionaries><ResourceDictionary x:Key="Dark"><SolidColorBrush x:Key="KindBadge" /></ResourceDictionary></ResourceDictionary.ThemeDictionaries>\n<DataTemplate><Border Background="{ThemeResource KindBadge}" /></DataTemplate>' },
        good: { 'TerminalApp/A.xaml': '<ResourceDictionary.ThemeDictionaries><ResourceDictionary x:Key="Dark"><SolidColorBrush x:Key="PageBackground" /></ResourceDictionary></ResourceDictionary.ThemeDictionaries>\n<Grid Background="{ThemeResource PageBackground}" />\n<DataTemplate><Border Background="{ThemeResource SubtleFillColorSecondaryBrush}" /></DataTemplate>' },
    },
    {
        name: 'expander-items',
        what: 'SettingsExpander.Items holds something that is no SettingsCard',
        past: 'cfcc8d475: each item gets the style of a card, and XAML throws for anything else',
        fix: 'Put it into SettingsExpander.ItemsHeader.',
        check(tree, see, bad) {
            for (const { name, text } of tree.xaml) {
                for (const items of text.matchAll(/<local:SettingsExpander\.Items>([\s\S]*?)<\/local:SettingsExpander\.Items>/g)) {
                    let depth = 0;
                    for (const tag of items[1].matchAll(/<(\/?)([\w:.]+)(?:"[^"]*"|[^">])*?(\/?)>/g)) {
                        if (tag[1]) {
                            depth--;
                            continue;
                        }
                        if (depth === 0) {
                            see();
                            if (tag[2] !== 'local:SettingsCard') bad(name, lineOf(text, items.index + items[0].indexOf(items[1]) + tag.index), tag[2]);
                        }
                        if (!tag[3]) depth++;
                    }
                }
            }
        },
        broken: { 'TerminalSettingsEditor/A.xaml': '<local:SettingsExpander.Items>\n<ItemsControl ItemsSource="{x:Bind ViewModel.KeptPrograms}"><Grid /></ItemsControl>\n</local:SettingsExpander.Items>' },
        good: { 'TerminalSettingsEditor/A.xaml': '<local:SettingsExpander.Items>\n<local:SettingsCard x:Uid="One"><Grid><ItemsControl /></Grid></local:SettingsCard>\n<local:SettingsCard x:Uid="Two" />\n</local:SettingsExpander.Items>' },
    },
    {
        name: 'cast-to-bare-class',
        what: 'try_as or as to a class of ours that has no interface of its own',
        past: 'a9f899e0d: the cast succeeds for any pane, and the call lands in another class',
        fix: 'Compare with the object you kept, or give the class an entry in an .idl.',
        check(tree, see, bad) {
            const bare = new Set();
            for (const { text } of tree.code) {
                for (const match of text.matchAll(/\b(?:struct|class)\s+(\w+)\s*(?:final\s*)?:\s*(?:public\s+)?(?:winrt::)?implements<\s*\1\s*,/g)) bare.add(match[1]);
            }
            bare.forEach(see);
            if (!bare.size) return;
            const cast = new RegExp(`\\b(?:try_as|as|try_capture)<(?:\\w+::)*(${[...bare].join('|')})>\\(`, 'g');
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(cast)) bad(name, lineOf(text, match.index), match[1]);
            }
        },
        broken: {
            'TerminalApp/A.h': 'class SettingsPaneContent : public winrt::implements<SettingsPaneContent, IPaneContent>\n{\n};',
            'TerminalApp/A.cpp': 'if (const auto settings = content.try_as<SettingsPaneContent>())',
        },
        good: {
            'TerminalApp/A.h': 'class SettingsPaneContent : public winrt::implements<SettingsPaneContent, IPaneContent>\n{\n};',
            'TerminalApp/A.cpp': 'if (const auto pane = content.try_as<IPaneContent>())',
        },
    },
    {
        name: 'heading-cast',
        what: 'an entry of the navigation is taken for a page with as<>, which throws for a heading',
        past: '205d5852e: a heading became the first entry, and Settings died as it loaded',
        fix: 'try_as, and go on to the next entry when it is null.',
        check(tree, see, bad) {
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/\b(try_as|as)<(?:\w+::)*NavigationViewItem(?:Header)?>\(/g)) {
                    see();
                    if (match[1] === 'as') bad(name, lineOf(text, match.index), match[0]);
                }
            }
        },
        broken: { 'TerminalSettingsEditor/A.cpp': 'const auto initialItem = SettingsNav().MenuItems().GetAt(0).as<MUX::Controls::NavigationViewItem>();' },
        good: { 'TerminalSettingsEditor/A.cpp': 'const auto initialItem = SettingsNav().MenuItems().GetAt(0).try_as<MUX::Controls::NavigationViewItem>();' },
    },
    {
        name: 'tooltip-on-link',
        what: 'ToolTipService::SetToolTip on a Hyperlink in a text',
        past: 'b6d8550bf, 152635cae: an access violation when the text is not on the page yet',
        fix: 'Leave it out while the text is being built. Once it is shown, allow it here and say how that is known.',
        allow: {
            'UIMarkdown/MarkdownToXaml.cpp a': 'the link was just made, and its first tooltip replaces none',
            'TerminalControl/EmbeddedLinkPreviews.h link (2 places)': 'only for a link on the page; the other is a HyperlinkButton, which is a control',
        },
        check(tree, see, bad) {
            for (const { name, text } of tree.code) {
                const links = new Set([...text.matchAll(/\bHyperlink(?:&)?\s+(\w+)\s*[;{,)]|\b(\w+)\s*(?:=|\{)\s*[^;]*\b(?:try_as|as)<[\w:]*\bHyperlink>\(/g)].map(match => match[1] ?? match[2]));
                for (const match of text.matchAll(/\bSetToolTip\(\s*(\w+)\s*,/g)) {
                    see();
                    if (links.has(match[1])) bad(name, lineOf(text, match.index), match[1]);
                }
            }
        },
        broken: { 'TerminalSettingsEditor/A.cpp': 'if (const auto link = item.try_as<WUX::Documents::Hyperlink>())\n{\n    WUX::Controls::ToolTipService::SetToolTip(link, box_value(topic));\n}' },
        good: { 'TerminalSettingsEditor/A.cpp': 'if (const auto link = item.try_as<WUX::Documents::Hyperlink>())\n{\n    link.NavigateUri(nullptr);\n}\nWUX::Controls::ToolTipService::SetToolTip(button, box_value(topic));' },
    },
    {
        name: 'uncaught-coroutine',
        what: 'fire_and_forget with code outside of its try',
        past: 'found by reading, in the previews of pictures and PDFs: an exception there ends every window',
        fix: 'Return safe_void_coroutine, which writes the exception to the log. Or put try around the whole body.',
        check(tree, see, bad) {
            for (const { name, text } of tree.code) {
                for (const match of text.matchAll(/\bfire_and_forget(?:\s+(?:\w+::)?(\w+)\s*\([^;{}]*\))?\s*(?:const\s*)?(?:noexcept\s*)?(try\s*)?\{/g)) {
                    see();
                    if (match[2]) continue;
                    const body = bodyFrom(text, match.index + match[0].length).trim();
                    const whole = /^try\s*\{/.exec(body);
                    const rest = whole ? body.slice(whole[0].length + bodyFrom(body, whole[0].length).length + 1) : body;
                    // Behind the try there may be only its catch.
                    if (!whole || rest.replace(/^\s*(?:CATCH_LOG\(\);?|catch\s*\([^)]*\)\s*\{[^{}]*\}\s*)+/, '').trim()) bad(name, lineOf(text, match.index), match[1] ?? 'a lambda');
                }
            }
        },
        broken: { 'TerminalControl/A.cpp': 'fire_and_forget LoadImage(std::shared_ptr<State> state)\n{\n    const apartment_context ui;\n    try\n    {\n        co_await resume_background();\n    }\n    catch (...) { failure = L"x"; }\n    co_await ui;\n    SetStatus(state->status, failure);\n}' },
        good: { 'TerminalControl/A.cpp': 'winrt::fire_and_forget A::_chooseFile()\ntry\n{\n    co_await resume_background();\n}\nCATCH_LOG()\nvoid B()\n{\n    [](int x) -> winrt::fire_and_forget {\n        try\n        {\n            co_await resume_background();\n        }\n        CATCH_LOG();\n    }(1);\n}' },
    },
    {
        name: 'unheld-this',
        what: 'a coroutine uses its object after a co_await without holding on to it',
        past: 'b2d9e400e for callbacks; in coroutines found by reading: closing Settings while its search runs',
        fix: 'get_strong() before the co_await, or get_weak() before it and a check behind it.',
        allow: {
            'TerminalApp/TabManagement.cpp _ExportTab': 'upstream\'s: one turn of the UI thread, right after the command was chosen, and the window can\'t be used behind the file dialog',
            'TerminalSettingsEditor/Profiles_Advanced.cpp _PickFileForBellSound': 'upstream\'s: the window can\'t be used behind the file dialog, so nobody closes the page',
            'TerminalSettingsModel/ActionMap.cpp FilterToSnippets': 'upstream\'s: it locks its cache, and its callers hold the settings',
            'WindowsTerminal/WindowEmperor.cpp _dispatchCommandlineCurrentDesktop': 'there is one WindowEmperor, for as long as the process',
        },
        check(tree, see, bad) {
            // Calling a static function of the class needs no object.
            const statics = new Set(tree.code.flatMap(({ text }) => [...text.matchAll(/\bstatic\b[^;{}()]*\b(\w+)\(/g)].map(match => match[1])));
            for (const one of tree.coroutines) {
                if (!one.owner) continue;
                see();
                if (/\b(?:get_strong|get_weak|shared_from_this|weak_from_this)\(\)/.test(one.before)) continue;
                if (/(?<![\w.>:])(?:_\w+|this)\b/.test(one.after.replace(/\b_\w+(?=\s*\()/g, name => (statics.has(name) ? '' : name)))) bad(one.file, one.line, one.method);
            }
        },
        broken: { 'TerminalSettingsEditor/A.cpp': 'safe_void_coroutine MainPage::SearchBox_TextChanged(const AutoSuggestBox& sender)\n{\n    const auto results = co_await _currentSearch;\n    _currentSearch = nullptr;\n}' },
        good: { 'TerminalSettingsEditor/A.cpp': 'safe_void_coroutine MainPage::SearchBox_TextChanged(const AutoSuggestBox& sender)\n{\n    const auto lifetime = get_strong();\n    const auto results = co_await _currentSearch;\n    _currentSearch = nullptr;\n}' },
    },
    {
        name: 'awaited-reference',
        what: 'a coroutine reads a parameter it got by reference after a co_await, when the caller may be gone',
        past: 'found by reading, next to unheld-this; no crash is known',
        fix: 'Take it by value, or copy it before the co_await.',
        allow: {
            'TerminalSettingsEditor/SearchIndex.cpp SearchAsync(query)': 'its one caller is a coroutine that waits for it, with the text in its own frame',
        },
        check(tree, see, bad) {
            for (const one of tree.coroutines) {
                for (const parameter of one.parameters) {
                    const name = /[^&]&\s*(\w+)\s*(?:=.*)?$/.exec(parameter)?.[1];
                    if (!name) continue;
                    see();
                    if (new RegExp(`(?<![\\w.>:])${name}\\b`).test(one.after)) bad(one.file, one.line, `${one.method}(${name})`);
                }
            }
        },
        broken: { 'TerminalApp/A.cpp': 'safe_void_coroutine A::Update(const CascadiaSettings& settings)\n{\n    const auto weak = get_weak();\n    co_await winrt::resume_background();\n    Read(settings.ActiveProfiles());\n}' },
        good: { 'TerminalApp/A.cpp': 'safe_void_coroutine A::Update(const CascadiaSettings& settings)\n{\n    const auto strongSettings = settings;\n    co_await winrt::resume_background();\n    Read(strongSettings.ActiveProfiles());\n}' },
    },
    {
        name: 'awaiting-loop',
        what: 'a loop over a list of the object itself waits in its body, while others add to that list',
        past: 'found by reading, in the search for the window on the current desktop',
        fix: 'Loop over a copy.',
        check(tree, see, bad) {
            for (const one of tree.coroutines) {
                for (const match of one.body.matchAll(/\bfor\s*\([^;()]*:\s*([^{};]+?)\)\s*\{/g)) {
                    if (!/\bco_await\b/.test(bodyFrom(one.body, match.index + match[0].length))) continue;
                    see();
                    if (/^_\w+$/.test(match[1])) bad(one.file, one.line, `${one.method}: ${match[1]}`);
                }
            }
        },
        broken: { 'WindowsTerminal/A.cpp': 'safe_void_coroutine WindowEmperor::_dispatch(CommandlineArgs args)\n{\n    for (const auto& w : _windows)\n    {\n        const auto id = co_await w->GetVirtualDesktopId();\n    }\n}' },
        good: { 'WindowsTerminal/A.cpp': 'safe_void_coroutine WindowEmperor::_dispatch(CommandlineArgs args)\n{\n    const auto windows = _windows;\n    for (const auto& w : windows)\n    {\n        const auto id = co_await w->GetVirtualDesktopId();\n    }\n}' },
    },
];

// ---- running them ----

function run(rule, tree) {
    let seen = 0;
    const found = [];
    rule.check(tree, () => { seen++; }, (file, line, what) => found.push({ file, line, what }));
    return { seen, found };
}

const problems = [];
const only = process.argv.slice(2).filter(one => !one.startsWith('-'));
const chosen = only.length ? rules.filter(rule => only.includes(rule.name)) : rules;
if (!chosen.length) problems.push(`No rule is called ${only.join(' or ')}.`);

if (process.argv.includes('--list')) {
    for (const { name, what, past } of rules) console.log(`${name}\n    ${what}\n    ${past}`);
    process.exit(0);
}

for (const rule of chosen) {
    // Each broken file on its own where there are several, so that one can't answer for another.
    const sources = Object.entries(rule.broken).filter(([name]) => name.endsWith('.cpp'));
    const cases = sources.length > 1 ? sources.map(([name]) => Object.entries(rule.broken).filter(([other]) => !other.endsWith('.cpp') || other === name)) : [Object.entries(rule.broken)];
    for (const files of cases) {
        if (!run(rule, new Tree(new Map(files))).found.length) problems.push(`${rule.name}: no longer finds the crash it is for (${files.at(-1)[0]} in \`broken\`).`);
    }
    const good = run(rule, new Tree(new Map(Object.entries(rule.good))));
    for (const { file, line, what } of good.found) problems.push(`${rule.name}: reports the fixed code too (${file}:${line} ${what}).`);
}

const other = process.argv.find(one => one.startsWith('--root='))?.slice('--root='.length);
const root = other ?? path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'src', 'cascadia');
const tree = Tree.read(root);
for (const rule of chosen) {
    const { seen, found } = run(rule, tree);
    const allowed = new Set();
    let wrong = 0;
    const times = new Map();
    for (const { file, what } of found) times.set(`${file} ${what}`, (times.get(`${file} ${what}`) ?? 0) + 1);
    for (const { file, line, what } of found) {
        const count = times.get(`${file} ${what}`);
        const key = `${file} ${what}${count > 1 ? ` (${count} places)` : ''}`;
        if (rule.allow?.[key]) {
            allowed.add(key);
            continue;
        }
        wrong++;
        problems.push(`src/cascadia/${file}:${line}: ${what}\n      ${rule.name}: ${rule.what}. Where that comes from: ${rule.past}.\n      ${rule.fix}`);
    }
    for (const key of Object.keys(rule.allow ?? {})) {
        if (!allowed.has(key)) problems.push(`${rule.name}: \`allow\` has "${key}", and that is not what is there now. Take it out, or correct the number of places.`);
    }
    if (!seen) problems.push(`${rule.name}: found nothing to look at, so it checked nothing.`);
    console.log(`${rule.name.padEnd(24)}${String(seen).padStart(5)} places${allowed.size ? `, ${allowed.size} allowed` : ''}${wrong ? `, ${wrong} WRONG` : ''}`);
}

if (problems.length) {
    console.log('');
    for (const problem of problems) console.log(`FAIL: ${problem}`);
    console.log(`\n${problems.length} problem(s). \`node tools/Check-CrashShapes.mjs --list\` says what each rule is for.`);
    process.exit(1);
}
console.log(`\nNone of the ${chosen.length} crash shapes is in ${tree.raw.size} files.`);
