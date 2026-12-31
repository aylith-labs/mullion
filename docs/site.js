// Shared by every page: display settings (theme, which feature-page sections
// show, relative or absolute dates), the settings popover in the header, and
// the date formatter the pages call after they render.
//
// Loaded synchronously from <head> so the theme and the section visibility are
// on <html> before the first paint -- no flash of the wrong theme, and no flash
// of a section that is about to be hidden.
(function () {
  "use strict";

  var KEY = "mullion-settings";
  // Keys earlier versions of the site used for the theme alone. Read once, so a
  // visitor's existing choice survives; never written again.
  var LEGACY_THEME_KEYS = ["theme", "wtfork-theme"];

  // Every section feature.html can render, in the order it renders them. The
  // ids are what the pages put in data-section="..." and what html.hide-<id>
  // hides in site.css.
  var SECTIONS = [
    { id: "media", label: "Screenshots", hint: "What it looks like" },
    { id: "problem", label: "Why it exists" },
    { id: "how", label: "How it works" },
    { id: "steps", label: "Try it" },
    { id: "settings", label: "Settings keys" },
    { id: "notes", label: "Worth knowing" },
    { id: "upstream", label: "What upstream did" },
    { id: "stats", label: "Change stats", hint: "Lines added and removed, files, commits" },
    { id: "commits", label: "Commits", hint: "Links to each commit on GitHub" }
  ];

  // How a before/after comparison (compare.js) opens, where the figure offers
  // that view: Hover and Split only line up on pixel-aligned pairs.
  var COMPARE_MODES = [
    { v: "hover", label: "Hover" },
    { v: "split", label: "Split" },
    { v: "side", label: "Side by side" },
    { v: "stack", label: "Stacked" }
  ];

  var DEFAULTS = {
    theme: "system",
    relativeDates: false,
    compareMode: "hover",
    sections: {
      media: true, problem: true, how: true, steps: true, settings: true,
      notes: true, upstream: true, stats: false, commits: false
    }
  };

  function defaults() { return JSON.parse(JSON.stringify(DEFAULTS)); }

  function sanitize(raw) {
    var s = defaults();
    if (!raw || typeof raw !== "object") { return s; }
    if (raw.theme === "light" || raw.theme === "dark" || raw.theme === "system") { s.theme = raw.theme; }
    if (typeof raw.relativeDates === "boolean") { s.relativeDates = raw.relativeDates; }
    for (var m = 0; m < COMPARE_MODES.length; m++) {
      if (raw.compareMode === COMPARE_MODES[m].v) { s.compareMode = raw.compareMode; }
    }
    if (raw.sections && typeof raw.sections === "object") {
      for (var i = 0; i < SECTIONS.length; i++) {
        var id = SECTIONS[i].id;
        if (typeof raw.sections[id] === "boolean") { s.sections[id] = raw.sections[id]; }
      }
    }
    return s;
  }

  function load() {
    try {
      var stored = localStorage.getItem(KEY);
      if (stored) { return sanitize(JSON.parse(stored)); }
      var s = defaults();
      for (var i = 0; i < LEGACY_THEME_KEYS.length; i++) {
        var t = localStorage.getItem(LEGACY_THEME_KEYS[i]);
        if (t === "light" || t === "dark" || t === "system") { s.theme = t; break; }
      }
      return s;
    } catch (e) {
      // Storage blocked, private mode, or a corrupt value: defaults, and the
      // page still works -- choices just last for this page view only.
      return defaults();
    }
  }

  function save() {
    try { localStorage.setItem(KEY, JSON.stringify(settings)); } catch (e) { /* not persisted */ }
  }

  var settings = load();
  var root = document.documentElement;
  var listeners = [];

  // ---------------------------------------------------------------- theme
  var darkQuery = window.matchMedia ? window.matchMedia("(prefers-color-scheme: dark)") : null;

  function effectiveTheme() {
    if (settings.theme !== "system") { return settings.theme; }
    return darkQuery && darkQuery.matches ? "dark" : "light";
  }

  // <picture> picks its <source> from a media query, which knows nothing about
  // an explicit Light/Dark choice. Rewrite the dark source's query to match it.
  function syncPictures(scope) {
    var sources = (scope || document).querySelectorAll('source[data-theme-source="dark"]');
    var media = settings.theme === "system" ? "(prefers-color-scheme: dark)"
      : settings.theme === "dark" ? "all" : "not all";
    for (var i = 0; i < sources.length; i++) { sources[i].media = media; }
  }

  function applyTheme() {
    if (settings.theme === "system") { root.removeAttribute("data-theme"); }
    else { root.setAttribute("data-theme", settings.theme); }
    syncPictures();
  }

  function applySections() {
    for (var i = 0; i < SECTIONS.length; i++) {
      var id = SECTIONS[i].id;
      root.classList.toggle("hide-" + id, !settings.sections[id]);
    }
  }

  // ---------------------------------------------------------------- dates
  var MONTHS = ["January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December"];

  function parseDate(iso) {
    var m = /^(\d{4})-(\d{2})-(\d{2})/.exec(iso || "");
    return m ? new Date(+m[1], +m[2] - 1, +m[3]) : null;
  }

  function longDate(d) { return d.getDate() + " " + MONTHS[d.getMonth()] + " " + d.getFullYear(); }

  var rtf = null;
  try { rtf = new Intl.RelativeTimeFormat("en", { numeric: "auto" }); } catch (e) { rtf = null; }

  function relative(iso, now) {
    var d = parseDate(iso);
    if (!d) { return iso; }
    now = now || new Date();
    var today = new Date(now.getFullYear(), now.getMonth(), now.getDate());
    var days = Math.round((d - today) / 86400000);   // negative = past
    var abs = Math.abs(days);
    var value, unit;
    if (abs < 14) { value = days; unit = "day"; }
    else if (abs < 60) { value = Math.round(days / 7); unit = "week"; }
    else if (abs < 365) { value = Math.round(days / 30.44); unit = "month"; }
    else { value = Math.round(days / 365.25); unit = "year"; }
    if (rtf) { return rtf.format(value, unit); }
    if (value === 0) { return "today"; }
    var n = Math.abs(value);
    var text = n + " " + unit + (n === 1 ? "" : "s");
    return value < 0 ? text + " ago" : "in " + text;
  }

  // Every date on the site is <time datetime="YYYY-MM-DD" data-date>. Its text
  // is whichever form the setting asks for; its tooltip ([data-tip]) is the
  // other one.
  function formatDates(scope) {
    var els = (scope || document).querySelectorAll("time[data-date]");
    for (var i = 0; i < els.length; i++) {
      var el = els[i];
      var iso = el.getAttribute("datetime");
      var d = parseDate(iso);
      if (!d) { continue; }
      if (settings.relativeDates) {
        el.textContent = relative(iso);
        el.setAttribute("data-tip", longDate(d) + " (" + iso + ")");
      } else {
        el.textContent = iso;
        el.setAttribute("data-tip", longDate(d) + ", " + relative(iso));
      }
    }
  }

  // ---------------------------------------------------------------- references
  // "#9368", "PR #20106", "microsoft-ui-xaml#4930", a commit, "doc/panes.md" or
  // an address in the text of any page becomes a link by itself, so nobody has
  // to remember to write one. A number alone is an upstream issue; GitHub sends
  // the number of a pull request on to it.
  //
  // tools/check-site.mjs runs what is between these two marks, and fails on a
  // reference in the site's text that this doesn't find.
  // refs:start
  var REPOS = {
    "": "microsoft/terminal",
    "microsoft/terminal": "microsoft/terminal",
    "microsoft-ui-xaml": "microsoft/microsoft-ui-xaml",
    "microsoft/microsoft-ui-xaml": "microsoft/microsoft-ui-xaml",
    "aylith-labs/mullion": "aylith-labs/mullion"
  };
  var REF = new RegExp([
    "(https?:\\/\\/[^\\s<>\"']*[^\\s<>\"'.,;:!?)\\]])",
    "(?:PR )?((?:[\\w.-]+\\/)?[\\w.-]*)#(\\d{3,5})(?!\\w)",
    "\\b((?:docs\\/)?docs?\\/[\\w-]+\\.md)\\b",
    "\\b((?=\\d*[a-f])(?=[a-f]*\\d)[0-9a-f]{9})\\b"
  ].join("|"), "g");
  function findRefs(text) {
    var found = [], m;
    REF.lastIndex = 0;
    while ((m = REF.exec(text))) {
      var repo = m[3] ? REPOS[m[2]] : "";
      var href = m[1] ? m[1]
        : m[3] ? repo && "https://github.com/" + repo + "/issues/" + m[3]
        : m[4] ? "https://github.com/aylith-labs/mullion/blob/main/" + m[4]
        : "https://github.com/aylith-labs/mullion/commit/" + m[5];
      if (href) { found.push({ at: m.index, end: m.index + m[0].length, href: href }); }
    }
    return found;
  }
  // refs:end

  // Inside code only what is all of it: a path or a commit, not part of a command.
  var NO_REFS = "a, button, pre, kbd, script, style, textarea, select, svg, title, [data-no-refs]";
  function linkRefs(scope) {
    var root = scope && scope.nodeType === 3 ? scope.parentNode : scope;
    if (!root || root.nodeType !== 1 || root.closest(NO_REFS)) { return; }
    var walk = document.createTreeWalker(scope, NodeFilter.SHOW_TEXT), texts = [], n;
    if (scope.nodeType === 3) { texts.push(scope); }
    while ((n = walk.nextNode())) { texts.push(n); }
    texts.forEach(function (node) {
      var text = node.nodeValue, at = 0, parent = node.parentNode;
      if (!/[#/]|[0-9a-f]{9}/.test(text) || parent.closest(NO_REFS)) { return; }
      var refs = findRefs(text), code = parent.closest("code");
      if (code) { refs = refs.filter(function (r) { return text === code.textContent && r.at === 0 && r.end === text.length; }); }
      if (!refs.length) { return; }
      var out = document.createDocumentFragment();
      refs.forEach(function (r) {
        out.appendChild(document.createTextNode(text.slice(at, r.at)));
        var a = out.appendChild(document.createElement("a"));
        a.href = r.href;
        a.textContent = text.slice(r.at, r.end);
        at = r.end;
      });
      out.appendChild(document.createTextNode(text.slice(at)));
      parent.replaceChild(out, node);
    });
  }
  // What the pages draw later, too. This runs before the browser paints it.
  function watchRefs() {
    linkRefs(document.body);
    new MutationObserver(function (changes) {
      changes.forEach(function (c) {
        Array.prototype.forEach.call(c.addedNodes, function (node) {
          if (node.isConnected && (node.nodeType === 1 || node.nodeType === 3)) { linkRefs(node); }
        });
      });
    }).observe(document.body, { childList: true, subtree: true });
  }

  function timeTag(iso) {
    return '<time datetime="' + iso + '" data-date>' + iso + "</time>";
  }

  // ---------------------------------------------------------------- apply
  function applyAll() {
    applyTheme();
    applySections();
    formatDates();
    syncControls();
    for (var i = 0; i < listeners.length; i++) {
      try { listeners[i](settings); } catch (e) { /* a page hook must not break the rest */ }
    }
  }

  function update(mutate) {
    mutate(settings);
    save();
    applyAll();
  }

  // Pages hide what only a script can drive behind html:not(.js).
  root.classList.add("js");
  applyTheme();
  applySections();

  if (darkQuery) {
    var onScheme = function () { if (settings.theme === "system") { applyAll(); } };
    if (darkQuery.addEventListener) { darkQuery.addEventListener("change", onScheme); }
    else if (darkQuery.addListener) { darkQuery.addListener(onScheme); }
  }

  // Another tab changed a setting: follow it.
  window.addEventListener("storage", function (e) {
    if (e.key !== KEY) { return; }
    try { settings = sanitize(JSON.parse(e.newValue)); } catch (err) { settings = defaults(); }
    applyAll();
  });

  // ---------------------------------------------------------------- popover
  var pop = null, trigger = null;

  function el(tag, attrs, html) {
    var n = document.createElement(tag);
    for (var k in attrs) { if (Object.prototype.hasOwnProperty.call(attrs, k)) { n.setAttribute(k, attrs[k]); } }
    if (html != null) { n.innerHTML = html; }
    return n;
  }

  function switchRow(name, label, hint) {
    var id = "set-" + name.replace(/\./g, "-");
    return '<label class="switch-row" for="' + id + '">' +
      '<span class="switch-text"><span class="switch-label">' + label + "</span>" +
      (hint ? '<span class="switch-hint">' + hint + "</span>" : "") + "</span>" +
      '<input type="checkbox" role="switch" class="switch" id="' + id + '" data-setting="' + name + '" />' +
      "</label>";
  }

  function buildPopover() {
    var themes = [
      { v: "light", label: "Light", icon: '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"/>' },
      { v: "system", label: "System", icon: '<rect x="3" y="4" width="18" height="12" rx="2"/><path d="M8 20h8M12 16v4"/>' },
      { v: "dark", label: "Dark", icon: '<path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"/>' }
    ];
    var seg = "";
    for (var i = 0; i < themes.length; i++) {
      var t = themes[i];
      seg += '<label class="seg-option"><input type="radio" name="theme" value="' + t.v + '" data-setting="theme" />' +
        '<svg viewBox="0 0 24 24" aria-hidden="true">' + t.icon + "</svg><span>" + t.label + "</span></label>";
    }
    var compareSeg = "";
    for (var c = 0; c < COMPARE_MODES.length; c++) {
      compareSeg += '<label class="seg-option" data-compare-option="' + COMPARE_MODES[c].v + '"><input type="radio" name="compareMode" value="' + COMPARE_MODES[c].v +
        '" data-setting="compareMode" /><span>' + COMPARE_MODES[c].label + "</span></label>";
    }
    // One row per section, each shown only when this page has that section.
    // The before/after view hangs off Screenshots: it means nothing with the
    // screenshots hidden, or on a page with no comparison to open.
    var rows = "";
    for (var j = 0; j < SECTIONS.length; j++) {
      rows += '<div class="pop-section" data-for-section="' + SECTIONS[j].id + '">' +
        switchRow("sections." + SECTIONS[j].id, SECTIONS[j].label, SECTIONS[j].hint) +
        (SECTIONS[j].id === "media"
          ? '<div class="pop-sub" data-compare-choice role="radiogroup" aria-labelledby="compare-choice-label">' +
              '<span class="pop-sub-label" id="compare-choice-label">Before and after open as</span>' +
              '<div class="segmented segmented-text">' + compareSeg + "</div></div>"
          : "") +
        "</div>";
    }

    var html =
      '<div class="pop-head">' +
        '<h2 id="settings-title">Display settings</h2>' +
        '<button type="button" class="icon-btn" data-close aria-label="Close settings">' +
          '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 6l12 12M18 6L6 18"/></svg></button>' +
      "</div>" +
      '<div class="pop-body">' +
        '<fieldset class="pop-group"><legend>Theme</legend>' +
          '<div class="segmented">' + seg + "</div></fieldset>" +
        '<fieldset class="pop-group"><legend>Dates</legend>' +
          switchRow("relativeDates", "Show dates as relative time", "&ldquo;3 weeks ago&rdquo; instead of 2026-09-13; hover a date for the other form") +
        "</fieldset>" +
        '<fieldset class="pop-group" data-sections-group><legend>Sections on this page</legend>' + rows +
        "</fieldset>" +
      "</div>" +
      '<div class="pop-foot"><button type="button" class="btn btn-quiet btn-sm" data-reset>Reset to defaults</button>' +
        '<span class="pop-saved" aria-live="polite"></span></div>';

    pop = el("div", { id: "settings-popover", "class": "settings-pop", role: "dialog", "aria-labelledby": "settings-title" }, html);
    document.body.appendChild(pop);

    pop.addEventListener("change", function (e) {
      var input = e.target;
      var name = input.getAttribute("data-setting");
      if (!name) { return; }
      update(function (s) {
        if (name === "theme") { s.theme = input.value; }
        else if (name === "compareMode") { s.compareMode = input.value; }
        else if (name === "relativeDates") { s.relativeDates = input.checked; }
        else if (name.indexOf("sections.") === 0) { s.sections[name.slice(9)] = input.checked; }
      });
    });
    pop.querySelector("[data-reset]").addEventListener("click", function () {
      update(function (s) { var d = defaults(); s.theme = d.theme; s.relativeDates = d.relativeDates; s.compareMode = d.compareMode; s.sections = d.sections; });
      var note = pop.querySelector(".pop-saved");
      note.textContent = "Defaults restored";
      setTimeout(function () { note.textContent = ""; }, 2000);
    });
  }

  // The views the page's comparisons offer between them (compare.js puts them
  // in data-modes), leaving out any figure that is down to a single image or
  // to nothing.
  function offeredCompareModes() {
    var figs = document.querySelectorAll("figure[data-compare][data-modes]:not(.no-media):not(.compare-no-before)");
    var out = [];
    for (var i = 0; i < figs.length; i++) {
      var m = figs[i].getAttribute("data-modes").split(" ");
      for (var k = 0; k < m.length; k++) { if (out.indexOf(m[k]) < 0) { out.push(m[k]); } }
    }
    return out;
  }

  // Which rows the popover shows, decided from the page as it is when the
  // popover opens: a section that is not on this page has nothing to toggle.
  function syncAvailability() {
    var any = false;
    var blocks = pop.querySelectorAll("[data-for-section]");
    for (var i = 0; i < blocks.length; i++) {
      var id = blocks[i].getAttribute("data-for-section");
      var here = !!document.querySelector('[data-section="' + id + '"]:not(.section-empty)');
      blocks[i].hidden = !here;
      any = any || here;
    }
    pop.querySelector("[data-sections-group]").hidden = !any;
    var offered = offeredCompareModes();
    pop.querySelector("[data-compare-choice]").hidden = !settings.sections.media || offered.length < 2;
    var options = pop.querySelectorAll("[data-compare-option]");
    for (var j = 0; j < options.length; j++) {
      options[j].hidden = offered.indexOf(options[j].getAttribute("data-compare-option")) < 0;
    }
    return offered;
  }

  function syncControls() {
    if (!pop) { return; }
    var offered = syncAvailability();
    // The view figures actually open in: the setting where they offer it,
    // otherwise their own default (compare.js decides the same way).
    var compare = offered.indexOf(settings.compareMode) >= 0 ? settings.compareMode
      : offered.indexOf("hover") >= 0 ? "hover" : "stack";
    var inputs = pop.querySelectorAll("[data-setting]");
    for (var i = 0; i < inputs.length; i++) {
      var input = inputs[i], name = input.getAttribute("data-setting");
      if (name === "theme") { input.checked = input.value === settings.theme; }
      else if (name === "compareMode") { input.checked = input.value === compare; }
      else if (name === "relativeDates") { input.checked = settings.relativeDates; }
      else if (name.indexOf("sections.") === 0) { input.checked = !!settings.sections[name.slice(9)]; }
    }
  }

  function position() {
    var r = trigger.getBoundingClientRect();
    var top = Math.round(r.bottom + 8);
    pop.style.top = top + "px";
    pop.style.right = Math.max(16, Math.round(window.innerWidth - r.right)) + "px";
    pop.style.maxHeight = "calc(100vh - " + (top + 16) + "px)";
  }

  function focusFirst() {
    var target = pop.querySelector('input[name="theme"]:checked') || pop.querySelector("input, button");
    if (target) { target.focus(); }
  }

  var native = typeof HTMLElement !== "undefined" && Object.prototype.hasOwnProperty.call(HTMLElement.prototype, "popover");

  function isOpen() {
    if (native) { try { return pop.matches(":popover-open"); } catch (e) { return false; } }
    return !pop.hidden;
  }

  function closePopover(returnFocus) {
    if (!isOpen()) { return; }
    if (native) { pop.hidePopover(); } else { pop.hidden = true; trigger.setAttribute("aria-expanded", "false"); }
    if (returnFocus) { trigger.focus(); }
  }

  function wirePopover() {
    trigger = document.querySelector("[data-settings-trigger]");
    if (!trigger) { return; }
    buildPopover();
    syncControls();
    trigger.setAttribute("aria-controls", pop.id);
    trigger.setAttribute("aria-haspopup", "dialog");
    trigger.setAttribute("aria-expanded", "false");
    trigger.hidden = false;

    if (native) {
      // popover="auto" gives Esc, light dismiss on an outside click, the top
      // layer, and focus returning to the trigger -- popovertarget is what lets
      // a click on the trigger close it instead of dismiss-then-reopen.
      pop.setAttribute("popover", "auto");
      trigger.setAttribute("popovertarget", pop.id);
      pop.addEventListener("beforetoggle", function (e) {
        if (e.newState === "open") { syncControls(); position(); }
      });
      pop.addEventListener("toggle", function (e) {
        var open = e.newState === "open";
        trigger.setAttribute("aria-expanded", String(open));
        if (open) { focusFirst(); }
      });
    } else {
      pop.hidden = true;
      trigger.addEventListener("click", function () {
        if (isOpen()) { closePopover(true); return; }
        syncControls();
        pop.hidden = false;
        trigger.setAttribute("aria-expanded", "true");
        position();
        focusFirst();
      });
      document.addEventListener("keydown", function (e) {
        if (e.key === "Escape" && isOpen()) { closePopover(true); }
      });
      document.addEventListener("mousedown", function (e) {
        if (isOpen() && !pop.contains(e.target) && !trigger.contains(e.target)) { closePopover(false); }
      });
    }

    pop.querySelector("[data-close]").addEventListener("click", function () { closePopover(true); });
    // Tabbing out of a non-modal popover closes it rather than leaving it
    // floating over content the keyboard has moved on to.
    pop.addEventListener("focusout", function (e) {
      var next = e.relatedTarget;
      if (next && !pop.contains(next) && next !== trigger) { closePopover(false); }
    });
    window.addEventListener("resize", function () { if (isOpen()) { position(); } });
  }

  // A styled dropdown in front of a native <select>. The select stays in the
  // page, hidden, as the source of truth: code keeps reading .value and
  // listening for "change", and calls refresh() after setting .value itself.
  // Keyboard follows the ARIA listbox pattern: arrows, Home/End, type-ahead,
  // Enter or Space to pick, Esc or Tab to close.
  var CHECK = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 8.5l3 3 6-7"/></svg>';
  var CHEVRON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M4 6l4 4 4-4"/></svg>';
  var dropdownCount = 0;

  function dropdown(select) {
    var id = "dd" + (++dropdownCount);
    var wrap = el("div", { "class": "dropdown" });
    var label = select.id ? document.querySelector('label[for="' + select.id + '"]') : null;
    var trigger = el("button", {
      type: "button", "class": "dropdown-trigger", "aria-haspopup": "listbox",
      "aria-expanded": "false", "aria-controls": id + "-list"
    });
    if (label) { label.id = label.id || id + "-label"; trigger.setAttribute("aria-labelledby", label.id + " " + id + "-value"); }
    trigger.innerHTML = '<span class="dropdown-value" id="' + id + '-value"></span>' + CHEVRON;
    var list = el("ul", { "class": "dropdown-menu", role: "listbox", id: id + "-list", tabindex: "-1", hidden: "" });
    if (label) { list.setAttribute("aria-labelledby", label.id); }
    var opts = Array.prototype.slice.call(select.options);
    opts.forEach(function (o, i) {
      var li = el("li", { role: "option", id: id + "-opt" + i, "data-value": o.value }, CHECK + "<span>" + o.innerHTML + "</span>");
      list.appendChild(li);
    });
    var items = list.children;
    select.parentNode.insertBefore(wrap, select);
    wrap.appendChild(select);
    wrap.appendChild(trigger);
    wrap.appendChild(list);
    select.hidden = true;
    select.tabIndex = -1;

    var active = 0, typed = "", typedAt = 0;

    function setActive(i) {
      active = Math.max(0, Math.min(items.length - 1, i));
      for (var k = 0; k < items.length; k++) { items[k].classList.toggle("active", k === active); }
      list.setAttribute("aria-activedescendant", items[active].id);
      items[active].scrollIntoView({ block: "nearest" });
    }
    function refresh() {
      var i = Math.max(0, select.selectedIndex);
      for (var k = 0; k < items.length; k++) { items[k].setAttribute("aria-selected", String(k === i)); }
      document.getElementById(id + "-value").innerHTML = opts[i] ? opts[i].innerHTML : "";
    }
    function isOpen() { return !list.hidden; }
    function open() {
      if (isOpen()) { return; }
      list.hidden = false;
      trigger.setAttribute("aria-expanded", "true");
      wrap.classList.toggle("drop-up", trigger.getBoundingClientRect().bottom + list.offsetHeight + 8 > window.innerHeight &&
        trigger.getBoundingClientRect().top > list.offsetHeight + 8);
      setActive(Math.max(0, select.selectedIndex));
      list.focus();
    }
    function close(focusTrigger) {
      if (!isOpen()) { return; }
      list.hidden = true;
      trigger.setAttribute("aria-expanded", "false");
      if (focusTrigger) { trigger.focus(); }
    }
    function pick(i) {
      var changed = select.selectedIndex !== i;
      select.selectedIndex = i;
      refresh();
      close(true);
      if (changed) { select.dispatchEvent(new Event("change", { bubbles: true })); }
    }

    trigger.addEventListener("click", function () { if (isOpen()) { close(true); } else { open(); } });
    trigger.addEventListener("keydown", function (e) {
      if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); open(); }
    });
    list.addEventListener("click", function (e) {
      var li = e.target.closest("li[role=option]");
      if (li) { pick(Array.prototype.indexOf.call(items, li)); }
    });
    list.addEventListener("mousemove", function (e) {
      var li = e.target.closest("li[role=option]");
      if (li) { var i = Array.prototype.indexOf.call(items, li); if (i !== active) { setActive(i); } }
    });
    list.addEventListener("keydown", function (e) {
      if (e.key === "ArrowDown") { e.preventDefault(); setActive(active + 1); }
      else if (e.key === "ArrowUp") { e.preventDefault(); setActive(active - 1); }
      else if (e.key === "Home" || e.key === "PageUp") { e.preventDefault(); setActive(0); }
      else if (e.key === "End" || e.key === "PageDown") { e.preventDefault(); setActive(items.length - 1); }
      else if (e.key === "Enter" || e.key === " ") { e.preventDefault(); pick(active); }
      else if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); close(true); }
      else if (e.key === "Tab") { close(false); }
      else if (e.key.length === 1 && !e.ctrlKey && !e.metaKey && !e.altKey) {
        e.preventDefault();
        var now = Date.now();
        typed = (now - typedAt > 700 ? "" : typed) + e.key.toLowerCase();
        typedAt = now;
        for (var k = 0; k < items.length; k++) {
          var n = (active + (typed.length === 1 ? 1 : 0) + k) % items.length;
          if (items[n].textContent.toLowerCase().indexOf(typed) === 0) { setActive(n); break; }
        }
      }
    });
    document.addEventListener("pointerdown", function (e) { if (isOpen() && !wrap.contains(e.target)) { close(false); } });
    list.addEventListener("focusout", function (e) { if (isOpen() && !wrap.contains(e.relatedTarget)) { close(false); } });

    refresh();
    return { refresh: refresh, trigger: trigger };
  }

  // The catalogue as a list shows it. A hub (an entry whose page links other
  // entries, features.js) is left out, since its entries are listed themselves.
  function catalogue() {
    return (window.FEATURES || []).filter(function (f) { return !f.hub; });
  }

  // The "Standout" tag: hand-picked headline features, explained on hover or focus.
  var STANDOUT_TIP = "A headline feature: one of the bigger additions, picked by hand";
  function standoutTag() {
    return '<span class="tag tag-success has-tip" tabindex="0" data-tip="' + STANDOUT_TIP + '">Standout</span>';
  }

  // For a feature the download does not have yet: features.js marks it (after).
  var NEXT = "In the next release";
  function nextTag(f) { return f.after && f.after === window.RELEASE ? '<small class="nx">' + NEXT + "</small>" : ""; }

  // One floating tooltip for every [data-tip], placed under its anchor (above
  // when there is no room) and kept inside the viewport, which a CSS-only
  // tooltip cannot do for a tag near either edge.
  var tip = null, tipFor = null;
  // Under the anchor, or above it when there is no room; inside the viewport.
  // align "center" for a tooltip, "start" for a popover read from its left edge.
  function place(box, anchor, align) {
    var r = anchor.getBoundingClientRect(), t = box.getBoundingClientRect();
    var want = align === "start" ? r.left : r.left + r.width / 2 - t.width / 2;
    var left = Math.min(Math.max(8, want), window.innerWidth - t.width - 8);
    var top = r.bottom + 8 + t.height > window.innerHeight ? Math.max(8, r.top - 8 - t.height) : r.bottom + 8;
    box.style.left = Math.round(left) + "px";
    box.style.top = Math.round(top) + "px";
  }
  // While it shows, the tooltip describes its anchor, as a title attribute
  // did, unless the anchor already names a description of its own.
  function showTip(anchor) {
    if (tipFor && tipFor !== anchor) { hideTip(); }
    tipFor = anchor;
    tip.textContent = anchor.getAttribute("data-tip");
    tip.classList.add("shown");
    if (!anchor.hasAttribute("aria-describedby")) {
      anchor.setAttribute("aria-describedby", "tooltip");
      anchor._tipDescribed = true;
    }
    place(tip, anchor, "center");
  }

  // An element marked .has-desc shows the .desc beside it in a popover, unless
  // that .desc is already on screen (a table showing descriptions inline, or a
  // touch screen; site.css). Unlike a tooltip it can hold links, so it stays
  // open while the pointer is over it, and Tab from its anchor moves into it.
  var descPop = null, popFor = null, popShow = 0, popHide = 0;
  function showPop(anchor) {
    clearTimeout(popHide);
    if (popFor === anchor) { return; }
    var desc = anchor.parentNode.querySelector(".desc");
    if (!desc || getComputedStyle(desc).display !== "none") { return; }
    hidePop();
    popFor = anchor;
    descPop.innerHTML = desc.innerHTML;
    descPop.hidden = false;
    anchor.setAttribute("aria-describedby", "desc-pop");
    place(descPop, anchor, "start");
  }
  function hidePop() {
    clearTimeout(popShow);
    if (popFor) { popFor.removeAttribute("aria-describedby"); }
    popFor = null;
    if (descPop) { descPop.hidden = true; }
  }
  function wireDescPopover() {
    descPop = el("div", { "class": "desc-pop", role: "tooltip", id: "desc-pop" });
    descPop.hidden = true;
    document.body.appendChild(descPop);
    document.addEventListener("pointerover", function (e) {
      if (e.pointerType !== "mouse" || !e.target.closest) { return; }
      var a = e.target.closest(".has-desc");
      clearTimeout(popShow);
      if (a) {
        clearTimeout(popHide);
        popShow = setTimeout(function () { showPop(a); }, 250);
      } else if (e.target.closest(".desc-pop")) {
        clearTimeout(popHide);
      } else if (popFor) {
        clearTimeout(popHide);
        popHide = setTimeout(hidePop, 180);
      }
    });
    var popQuiet = false;
    document.addEventListener("focusin", function (e) {
      var a = e.target.closest && e.target.closest(".has-desc");
      if (a) { if (!popQuiet) { showPop(a); } } else if (!descPop.contains(e.target)) { hidePop(); }
    });
    // A tap focuses nothing in some browsers, so a click on a button that
    // owns a popover opens it too.
    document.addEventListener("click", function (e) {
      var a = e.target.closest && e.target.closest("button.has-desc");
      if (a) { showPop(a); }
    });
    // The popover sits at the end of <body>, so Tab is steered: from its
    // anchor into its links, and out of its last link to whatever follows the
    // anchor. Shift+Tab from the first link returns to the anchor.
    function tabbables(scope) {
      return Array.prototype.filter.call(scope.querySelectorAll('a[href], button, input, select, textarea, [tabindex]'), function (x) {
        return x.tabIndex >= 0 && !x.disabled && x.getClientRects().length > 0;
      });
    }
    document.addEventListener("keydown", function (e) {
      if (e.key === "Escape") {
        var back = descPop && descPop.contains(document.activeElement) ? popFor : null;
        hidePop();
        // Back on the anchor, closed: the focus must not reopen it.
        if (back) { popQuiet = true; back.focus(); popQuiet = false; }
        return;
      }
      if (e.key !== "Tab" || !popFor || descPop.hidden) { return; }
      var inside = tabbables(descPop);
      if (!inside.length) { return; }
      var at = inside.indexOf(document.activeElement);
      if (document.activeElement === popFor && !e.shiftKey) {
        e.preventDefault();
        inside[0].focus();
      } else if (at === 0 && e.shiftKey) {
        e.preventDefault();
        popFor.focus();
      } else if (at === inside.length - 1 && !e.shiftKey) {
        e.preventDefault();
        var page = tabbables(document.body).filter(function (x) { return !descPop.contains(x); });
        var next = page[page.indexOf(popFor) + 1], from = popFor;
        hidePop();
        (next || from).focus();
      }
    });
    // Scrolling the page moves the anchor away; scrolling a list inside the
    // popover does not.
    window.addEventListener("scroll", function (e) {
      if (!(e.target.nodeType === 1 && descPop.contains(e.target))) { hidePop(); }
    }, { passive: true, capture: true });
  }
  function hideTip() {
    if (tip) { tip.classList.remove("shown"); }
    if (tipFor && tipFor._tipDescribed) { tipFor.removeAttribute("aria-describedby"); tipFor._tipDescribed = false; }
    tipFor = null;
  }
  function wireTips() {
    // Created up front so aria-describedby="tooltip" always resolves.
    tip = el("div", { "class": "tooltip", role: "tooltip", id: "tooltip" });
    document.body.appendChild(tip);
    document.addEventListener("mouseover", function (e) {
      var a = e.target.closest && e.target.closest("[data-tip]");
      // A button whose menu is open needs no tooltip: it would cover the menu.
      if (a && a.getAttribute("aria-expanded") === "true") { hideTip(); }
      else if (a && a !== tipFor) { showTip(a); } else if (!a && tipFor) { hideTip(); }
    });
    document.addEventListener("focusin", function (e) {
      var a = e.target.closest && e.target.closest("[data-tip]");
      if (a) { showTip(a); } else { hideTip(); }
    });
    document.addEventListener("focusout", hideTip);
    document.addEventListener("keydown", function (e) { if (e.key === "Escape") { hideTip(); } });
    window.addEventListener("scroll", hideTip, { passive: true });
  }

  function onReady() {
    wireTips();
    wirePopover();
    wireDescPopover();
    syncPictures();
    formatDates();
    watchRefs();
  }

  if (document.readyState === "loading") { document.addEventListener("DOMContentLoaded", onReady); }
  else { onReady(); }

  window.Mullion = {
    settings: function () { return settings; },
    setTheme: function (v) { update(function (s) { s.theme = v; }); },
    sections: SECTIONS,
    onChange: function (fn) { listeners.push(fn); },
    formatDates: formatDates,
    hideTip: hideTip,
    syncPictures: syncPictures,
    timeTag: timeTag,
    dropdown: dropdown,
    standoutTag: standoutTag,
    nextTag: nextTag,
    NEXT: NEXT,
    catalogue: catalogue,
    relative: relative,
    effectiveTheme: effectiveTheme
  };
})();
