// Home, About and Compare: the popovers and menus, the prompt that copies
// itself, the seven tabs, Find a feature, and the comparison with Windows
// Terminal. Each part starts only where its markup is on the page. site.js
// (theme, dates, tooltips) is loaded before this.
(function () {
  "use strict";

  // The docs folder, wherever the page itself is.
  var BASE = new URL(".", document.currentScript.src).href;

  function $(s, r) { return (r || document).querySelector(s); }
  function all(s, r) { return [].slice.call((r || document).querySelectorAll(s)); }
  function up(e, s) { return e.target.closest ? e.target.closest(s) : null; }
  function tag(n, c, t) { var x = document.createElement(n); if (c) { x.className = c; } if (t) { x.textContent = t; } return x; }

  // Beside a feature that the download does not have yet (features.js, after).
  var NEXT = Mullion.NEXT;

  // A sentence about something the download does not have yet carries the mark
  // for as long as features.js says so.
  all("[data-next]").forEach(function (at) {
    var f = (window.FEATURES || []).find(function (x) { return x.id === at.getAttribute("data-next"); });
    if (f && f.after && f.after === window.RELEASE) { at.append(tag("small", "nx", NEXT)); }
  });

  // A capture in both themes, or a part of one. p: { b, w, h, x, o } as in
  // find.js; the image is moved inside a box of the part's own shape.
  function picture(p, alt) {
    var o = p.o || [0, 0, 0, 0], W = p.w + o[1] + o[3], H = p.h + o[0] + o[2];
    var box = tag("span", "crop"), pic = tag("picture"), dark = tag("source"), img = new Image(W, H), x = "." + (p.x || "png");
    box.style.aspectRatio = p.w + " / " + p.h;
    dark.media = "(prefers-color-scheme: dark)";
    dark.setAttribute("data-theme-source", "dark");
    dark.srcset = BASE + "media/" + p.b + "-dark" + x;
    pic.append(dark, img);
    Mullion.syncPictures(pic);
    img.alt = alt;
    img.draggable = false;
    img.decoding = "async";
    img.style.width = W / p.w * 100 + "%";
    img.style.left = -o[3] / p.w * 100 + "%";
    img.style.top = -o[0] / p.h * 100 + "%";
    img.src = BASE + "media/" + p.b + "-light" + x;
    box.append(pic);
    return box;
  }

  // ---------------------------------------------------------------- theme button
  // Its icon is the theme on the page now (home.css); its name says which
  // choice that comes from.
  function face() {
    var b = $(".theme-btn"); if (!b) { return; }
    var set = Mullion.settings().theme, now = Mullion.effectiveTheme();
    var label = "Theme: " + (set === "system" ? "System (" + now + " now)" : set === "dark" ? "Dark" : "Light");
    b.setAttribute("aria-label", label);
    b.setAttribute("data-tip", label);
    all("[data-theme-set]").forEach(function (m) { m.setAttribute("aria-checked", String(m.getAttribute("data-theme-set") === set)); });
  }
  Mullion.onChange(face);
  face();

  // ---------------------------------------------------------------- popovers
  // A button names its popover in data-pop and how it opens in data-when:
  // hover (also on focus), click, or menu. One is open at a time.
  var timer = 0, touch = false, openNow = null;

  // Below the button if it fits, else above it, else the page scrolls to make
  // room, unless it was only pointed at. What still does not fit scrolls inside.
  // The header takes 56px from the room above.
  function fit(pop, by, pointed) {
    function room() { var b = by.getBoundingClientRect(); return { up: b.top - 74, down: innerHeight - b.bottom - 18, top: b.top }; }
    pop.classList.remove("up");
    pop.style.maxHeight = "";
    var need = pop.offsetHeight, m = room();
    if (need > m.down && need > m.up && !pointed && !up({ target: by }, ".site-header")) {
      scrollBy({ top: Math.min(need - m.down, m.top - 72), behavior: "instant" });
      m = room();
    }
    // On a phone the second install button is under the first: a card that
    // would cover it opens above.
    var next = by.closest(".acts .anchor:first-child") && $(".sp-m", by.closest(".acts"));
    var under = next && next.getBoundingClientRect().top >= by.getBoundingClientRect().bottom;
    var above = need > m.down && m.up > m.down || under && m.up >= 280;
    pop.classList.toggle("up", !!above);
    pop.style.maxHeight = Math.max(above ? m.up : m.down, 200) + "px";
  }

  function show(pop, by, pointed) {
    clearTimeout(timer);
    if (openNow && openNow.pop === pop) { return; }
    shut(false);
    Mullion.hideTip();
    var wide = document.documentElement.clientWidth, host = by.closest("section");
    pop.hidden = false;
    pop.style.marginLeft = "";
    pop.style.maxWidth = wide - 32 + "px";
    if (host) { host.classList.add("has-pop"); }
    by.setAttribute("aria-expanded", "true");
    openNow = { pop: pop, by: by, host: host };
    var r = pop.getBoundingClientRect();
    var dx = r.right > wide - 16 ? wide - 16 - r.right : r.left < 16 ? 16 - r.left : 0;
    if (dx && !pop.classList.contains("theme-menu")) { pop.style.marginLeft = dx + "px"; }
    fit(pop, by, pointed);
  }

  function shut(focus) {
    clearTimeout(timer);
    if (!openNow) { return; }
    var o = openNow;
    openNow = null;
    o.pop.hidden = true;
    o.pop.classList.remove("tapped");
    if (o.host) { o.host.classList.remove("has-pop"); }
    o.by.setAttribute("aria-expanded", "false");
    var s = $(".ppop-s", o.pop);
    if (s) { s.textContent = said.textContent = ""; }
    if (focus) { quiet(o.by); }
  }
  // Focus without the popover that focus would open.
  function quiet(by) { by._quiet = true; by.focus({ preventScroll: true }); by._quiet = false; }
  function later(ms, fn) { clearTimeout(timer); timer = setTimeout(fn, ms); }
  function popOf(by) { return document.getElementById(by.getAttribute("data-pop")); }

  document.addEventListener("pointerdown", function (e) {
    touch = e.pointerType === "touch";
    if (openNow && !openNow.pop.contains(e.target) && !openNow.by.contains(e.target)) { shut(false); }
  }, true);
  document.addEventListener("pointerover", function (e) {
    if (e.pointerType === "touch") { return; }
    var t = up(e, "[data-when=hover]");
    if (t) {
      if (openNow && openNow.by === t) { clearTimeout(timer); }
      else { later(160, function () { show(popOf(t), t, true); openNow.hover = true; }); }
      return;
    }
    if (openNow && openNow.hover) {
      if (openNow.pop.contains(e.target)) { clearTimeout(timer); } else { later(260, function () { shut(false); }); }
    } else if (!openNow) { clearTimeout(timer); }
  });
  document.addEventListener("focusin", function (e) {
    var t = up(e, "[data-when=hover]");
    if (t && !t._quiet && !touch && t.matches(":focus-visible")) { show(popOf(t), t); }
    else if (openNow && !openNow.pop.contains(e.target) && !openNow.by.contains(e.target)) { shut(false); }
    if (openNow && openNow.pop.contains(e.target)) { openNow.hover = false; clearTimeout(timer); }
  });

  // ---------------------------------------------------------------- the install prompt
  // The text is the one in the link that opens Claude Code, so the two can't
  // differ. The word "Copied" is taken away first, so a second copy
  // shows and speaks it again.
  var said = tag("div", "said"), saying = 0;
  said.setAttribute("role", "status");
  document.body.appendChild(said);

  function prompt() { return new URL($("[data-open-in]").href).searchParams.get("q"); }
  function copyPrompt(pop, by) {
    var s = $(".ppop-s", pop);
    s.textContent = "";
    quiet(by);
    copy(prompt(), pop, by, function (ok) {
      s.classList.toggle("bad", !ok);
      s.textContent = ok ? "Copied" : "Not copied";
    });
  }

  // Copies text and says so, unless the popover is closed by then.
  function copy(text, pop, by, tell) {
    clearTimeout(saying);
    said.textContent = "";
    function done(ok) {
      clearTimeout(saying);
      saying = setTimeout(function () {
        if (!openNow || openNow.pop !== pop) { return; }
        said.textContent = ok ? "Copied" : "Not copied";
        tell(ok);
      }, 120);
    }
    function fallback() {
      var ta = tag("textarea"), ok = false;
      ta.value = text;
      ta.style.cssText = "position:fixed;opacity:0";
      ta.setAttribute("aria-hidden", "true");
      pop.appendChild(ta);
      ta.select();
      try { ok = document.execCommand("copy"); } catch (x) { ok = false; }
      ta.remove();
      quiet(by);
      done(ok);
    }
    if (navigator.clipboard && navigator.clipboard.writeText) { navigator.clipboard.writeText(text).then(function () { done(true); }, fallback); }
    else { fallback(); }
  }

  // ---------------------------------------------------------------- the prompt in an agent
  // The agents are the ones in the page's "All 17 agents" list, in its order.
  // Here is how each takes a prompt for a session that stays open: a link that
  // opens it with the prompt typed in, or the start of a command that the prompt
  // goes behind. Both only as its own documentation or source has it. One that
  // is not here, or has neither, gets the prompt to paste. k is more words to
  // find it by.
  var TAKES = {
    "Claude Code": { k: "anthropic" },
    "Codex": { run: "codex", k: "openai chatgpt" },              // learn.chatgpt.com/docs/developer-commands, codex-rs/tui/src/cli.rs
    "Copilot": { run: "copilot -i", k: "github" },               // docs.github.com, Copilot CLI command reference
    "Devin": { run: "devin", k: "cognition" },                   // docs.devin.ai/cli/reference/commands
    "Droid": { run: "droid", k: "factory" },                     // docs.factory.com/droid-cli/cli-reference
    "Kimi": { k: "moonshot" },                                   // its --prompt answers once and quits
    "Mastra Code": { run: "mastracode --tui-initial-prompt" },   // code.mastra.ai
    "pi": { run: "pi" },                                         // pi-mono, packages/coding-agent/docs/cli.md
    "omp": { run: "omp", k: "oh my pi" },                        // oh-my-pi, docs/cli-reference.md
    "Hermes": { run: "hermes chat -q", k: "nous" },              // hermesagent.com/docs/reference/cli-commands
    "opencode": { run: "opencode --prompt", k: "open code" },    // opencode, docs/v1/content/cli.mdx
    "Qoder": { run: "qoder -i" },                                // docs.qoder.com/cli/cli-reference
    "Qwen": { run: "qwen -i", k: "code alibaba" },               // qwen-code, docs/users/configuration/settings.md
    "Kilo": { run: "kilo --prompt", k: "code" },                 // kilo.ai/docs, CLI reference
    "Cursor": { link: "cursor://anysphere.cursor-deeplink/prompt?text=" }, // cursor.com/docs/reference/deeplinks
    "Antigravity": { run: "agy -i", k: "google agy" },           // antigravity.google/docs, common CLI commands
    "Grok": { run: "grok", k: "xai" }                            // grok-build, xai-grok-pager/src/app/cli.rs
  };
  var agm = $(".agm");
  if (agm) {
    var agIn = $("input", agm), agList = $(".ag-l", agm), agNone = $(".ag-0", agm), agLine = $(".ag-d", agm), agRows = [], agOn = null;
    all("#ag li").forEach(function (li, i) {
      var name = li.textContent.trim(), t = TAKES[name] || {}, own = !i && $("a", agList), a = own || tag(t.link ? "a" : "button");
      var id = name.toLowerCase().replace(/\W+/g, "-"), word = tag("small");
      if (t.link) { a.href = t.link + encodeURIComponent(prompt()); }
      if (a.localName === "button") { a.type = "button"; }
      a.id = "ag-" + id;
      a.tabIndex = -1;
      a.setAttribute("role", "option");
      a.innerHTML = '<svg aria-hidden="true"><use href="' + BASE + "agents.svg#" + (/^(droid|omp)$/.test(id) || !TAKES[name] ? "other" : id) + '"/></svg>';
      a.append(tag("span", "", name), word);
      agList.append(a);
      var r = { a: a, word: word, says: a.href ? "Opens" : t.run ? "Copies command" : "Copies prompt", run: t.run, name: name.toLowerCase().split(" "), more: (t.k || "").split(" ") };
      r.line = a.href ? "Needs " + name + ". You press Enter there." : t.run ? "PowerShell: " : "Start " + name + ", then paste the prompt.";
      agRows.push(r);
    });

    var agShown = function () { return agRows.filter(function (r) { return !r.a.hidden; }); };
    // The row that Enter presses. The focus stays in the field.
    var agGo = function (r, still) {
      agOn = r || null;
      agRows.forEach(function (x) { x.a.setAttribute("aria-selected", String(x === r)); });
      agLine.hidden = !r;
      if (!r) { agIn.removeAttribute("aria-activedescendant"); return; }
      agIn.setAttribute("aria-activedescendant", r.a.id);
      r.a.setAttribute("aria-describedby", agLine.id);
      agLine.textContent = r.line;
      if (r.run) { agLine.append(tag("code", "", r.run + " …")); }
      if (!still) { r.a.scrollIntoView({ block: "nearest", behavior: "instant" }); }
    };
    // Names with a word that starts with what is typed, or else ones that have
    // it inside, or else the other words.
    var agFind = function () {
      var asked = agIn.value.toLowerCase().trim().split(/\s+/), any = false;
      [0, 1, 2].forEach(function (pass) {
        if (any) { return; }
        agRows.forEach(function (r) {
          r.a.hidden = !asked.every(function (q) { return (pass === 2 ? r.name.concat(r.more) : r.name).some(function (w) { var at = w.indexOf(q); return pass === 1 ? at >= 0 : at === 0; }); });
          any = any || !r.a.hidden;
        });
      });
      agList.hidden = !any;
      agNone.hidden = any;
      if (!any) { said.textContent = $("p", agNone).textContent; } else { said.textContent = ""; }
      // "cod" is for Codex before Claude Code, though that one is first.
      var l = agShown(), typed = asked.join(" ");
      agGo(typed && l.filter(function (r) { return r.name.join(" ").indexOf(typed) === 0; })[0] || l[0]);
    };
    var agSay = function (x, says, ok) { x.textContent = says; x.classList.toggle("ok", ok === true); x.classList.toggle("bad", ok === false); };
    var agPlain = function () {
      agRows.forEach(function (r) { agSay(r.word, r.says); });
      agSay($("button", agNone), "Copy prompt");
    };
    // The command for PowerShell. In its single quotes only the quote itself
    // means something, and two of them are one; lines stay lines.
    var agPress = function (r) {
      var x = r ? r.word : $("button", agNone), by = document.activeElement;
      agPlain();
      copy(r && r.run ? r.run + " '" + prompt().replace(/'/g, "''") + "'" : prompt(), agm, agm.contains(by) ? by : agIn, function (ok) { agSay(x, ok ? "Copied" : "Not copied", ok); });
    };
    agIn.addEventListener("input", function () { agPlain(); agFind(); });
    agIn.addEventListener("keydown", function (e) {
      var l = agShown(), i = l.indexOf(agOn);
      if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); if (l.length) { agGo(l[(i + (e.key === "ArrowDown" ? 1 : -1) + l.length) % l.length]); } }
      else if (e.key === "Enter" && !e.isComposing) { e.preventDefault(); (agOn ? agOn.a : $("button", agNone)).click(); }
    });
    // A press leaves the focus where it is.
    agList.addEventListener("mousedown", function (e) { if (up(e, "[role=option]")) { e.preventDefault(); } });
    agList.addEventListener("pointermove", function (e) { var a = up(e, "[role=option]"), r = agRows.filter(function (x) { return x.a === a; })[0]; if (r && r !== agOn) { agGo(r, true); } });
    agm.addEventListener("click", function (e) {
      var a = up(e, "[role=option], .ag-0 button"), r = agRows.filter(function (x) { return x.a === a; })[0];
      if (!a) { return; }
      if (a.href) { shut(true); return; }
      if (r) { agGo(r, true); }
      agPress(r);
    });
    // A tap on the arrow leaves the keyboard of a phone away: the whole list is
    // there to scroll, and a tap on the field brings it.
    var agOpen = function (tapped) {
      agIn.value = "";
      agPlain();
      agFind();
      agList.scrollTop = 0;
      if (!tapped) { agIn.focus({ preventScroll: true }); }
    };
  }

  document.addEventListener("click", function (e) {
    var b;
    if (up(e, ".pop [data-close]")) { shut(true); return; }
    if ((b = up(e, "[data-theme-set]"))) { shut(true); Mullion.hideTip(); Mullion.setTheme(b.getAttribute("data-theme-set")); return; }
    if (!(b = up(e, "[data-pop]"))) { return; }
    var pop = popOf(b), how = b.getAttribute("data-when"), was = openNow && openNow.pop === pop;
    if (b.hasAttribute("data-copies")) { show(pop, b); openNow.hover = !touch; copyPrompt(pop, b); return; }
    if (how === "hover") {
      // A mouse press or Enter follows the link; a tap opens the card, which
      // holds the link.
      if (touch) { e.preventDefault(); if (was) { shut(false); } else { show(pop, b); pop.classList.add("tapped"); fit(pop, b); } }
      return;
    }
    if (was) { shut(true); return; }
    show(pop, b);
    if (pop === agm) { agOpen(touch && e.detail > 0); fit(pop, b); return; }
    var first = how === "menu" ? $("[aria-checked=true]", pop) || $("[role=menuitem]", pop) : $("button", pop);
    if (first) { first.focus({ preventScroll: true }); }
  });

  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && openNow && openNow.pop === agm && agIn.value) { e.stopPropagation(); e.preventDefault(); agIn.value = ""; agIn.focus({ preventScroll: true }); agIn.dispatchEvent(new Event("input")); return; }
    if (e.key === "Escape" && openNow) { e.stopPropagation(); e.preventDefault(); shut(openNow.pop.contains(document.activeElement)); return; }
    var it = up(e, ".menu [role^=menuitem]");
    if (it) {
      var l = all("[role^=menuitem]", it.parentElement), i = l.indexOf(it);
      var j = { ArrowDown: i + 1, ArrowUp: i - 1, Home: 0, End: l.length - 1 }[e.key];
      if (j !== undefined) { e.preventDefault(); l[(j + l.length) % l.length].focus(); }
      else if (e.key === "Tab") { shut(true); }
      else if (e.key === " " && it.href) { e.preventDefault(); e.stopPropagation(); it.click(); }
      return;
    }
    if (e.key === "ArrowDown" && up(e, "[data-when=menu]")) { e.preventDefault(); if (openNow && openNow.pop === agm) { agIn.focus(); } else { up(e, "[data-when=menu]").click(); } }
  }, true);

  // ---------------------------------------------------------------- the seven tabs
  // The open tab is in the address, so a link can lead to it.
  var tw = $(".tw");
  if (tw) {
    var tabs = all("[role=tab]", tw);
    var pick = function (tab, quietly) {
      tabs.forEach(function (t) {
        var on = t === tab;
        t.setAttribute("aria-selected", String(on));
        t.tabIndex = on ? 0 : -1;
        document.getElementById(t.getAttribute("aria-controls")).classList.toggle("on", on);
      });
      if (!quietly) { history.replaceState(history.state, "", location.pathname + location.search + (tab === tabs[0] ? "" : "#" + tab.getAttribute("data-tab"))); }
    };
    var fromAddress = function () {
      var t = tabs.filter(function (x) { return "#" + x.getAttribute("data-tab") === location.hash; })[0];
      if (t) { pick(t, true); }
    };
    fromAddress();
    addEventListener("hashchange", fromAddress);
    tw.addEventListener("click", function (e) { var t = up(e, "[role=tab]"); if (t) { pick(t); } });
    tw.addEventListener("keydown", function (e) {
      var t = up(e, "[role=tab]"), i = tabs.indexOf(t), n = tabs.length; if (!t) { return; }
      var j = { ArrowDown: i + 1, ArrowRight: i + 1, ArrowUp: i - 1, ArrowLeft: i - 1, Home: 0, End: n - 1 }[e.key];
      if (j === undefined) { return; }
      e.preventDefault();
      t = tabs[(j + n) % n];
      pick(t);
      t.focus({ preventScroll: true });
    });
    tw.addEventListener("change", function (e) {
      if (e.target.name === "edge") {
        tw.setAttribute("data-strip", e.target.value);
        $(".tw-strip", tw).setAttribute("aria-orientation", /left|right/.test(e.target.value) ? "vertical" : "horizontal");
      } else if (e.target.name === "pipe-op") {
        all(".jv-x", tw).forEach(function (x) { x.hidden = x.getAttribute("data-op") !== e.target.value; });
      }
    });
  }

  // ---------------------------------------------------------------- find a feature
  var finder = $(".find");
  if (finder) { startFinder(finder); }

  function startFinder(root) {
    var input = $(".find-in input", root), list = $(".find-l", root), at = 0;
    var text = tag("div"), order = Object.keys(window.FIND);
    var features = Mullion.catalogue().filter(function (f) { return !f.notPublic && !f.maintainer; }).map(function (f) {
      var own = window.FIND[f.id] || {}, i = order.indexOf(f.id);
      // The catalogue's descriptions are HTML; only their words are wanted.
      text.innerHTML = f.desc;
      var desc = text.textContent;
      var t = own.t || f.title, d = own.d || desc;
      return {
        id: f.id, t: t, d: d, p: own.p, date: f.dateAdded, next: f.after === window.RELEASE, n: i < 0 ? order.length : i,
        // Where a word is looked for, and what finding it there is worth. Names
        // of services people can't get yet are no use as search words.
        s: [[t, 8], [own.k, 6], [f.title, 4], [d, 3], [desc + " " + f.catLabel, 1]].map(function (x) { return [words((x[0] || "").replace(/stith|shefrd/gi, " ")), x[1]]; })
      };
    }).sort(function (a, b) { return a.n - b.n; });
    var total = features.length;

    // A text as " word word": every word can be found by its beginning.
    function words(x) { return " " + x.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, " ").trim(); }
    // What a feature is worth to a search: each word has to be somewhere in it,
    // itself or one that means the same; 0 when one is missing. A filler word
    // may be missing.
    function worth(f, asked) {
      var sum = 0;
      for (var i = 0; i < asked.length; i++) {
        var best = 0;
        asked[i].forEach(function (w, same) {
          f.s.forEach(function (x) { if (x[0].indexOf(" " + w) >= 0) { best = Math.max(best, same ? x[1] / 2 : x[1]); } });
        });
        if (!best && !asked[i].filler) { return 0; }
        sum += asked[i].filler ? best / 10 : best;
      }
      return sum;
    }
    // The words of a search, each with those that mean the same. Small words
    // count only when there is nothing else. Fillers say little about a feature
    // ("open pdf", "dropdown terminal"): beside other words they only break ties.
    function ask(q) {
      var all = words(q).trim().split(" "), big = all.filter(function (w) { return !/^(a|an|the|to|in|on|of|for|and|or|my|how|do|does|i|is|it|with|from|when|can)$/.test(w); });
      if (!big.length) { big = all; }
      function filler(w) { return /^(open|terminals?|windows?|mullion)$/.test(w); }
      var only = big.every(filler);
      return big.map(function (w) {
        var one = w.length > 3 ? w.replace(/s$/, "") : w, out = [one];
        window.FIND_SAME.forEach(function (g) { if (g.some(function (x) { return one.length > 2 && x.indexOf(one) === 0; })) { out = out.concat(g); } });
        out.filler = !only && filler(w);
        return out;
      });
    }

    function link(f) { return BASE + "feature.html?id=" + encodeURIComponent(f.id); }
    function date(f) { var x = tag("span"); x.innerHTML = Mullion.timeTag(f.date); return x.firstChild; }

    list.append.apply(list, features.slice().sort(function (a, b) { return b.date.localeCompare(a.date); }).map(function (f) {
      var li = tag("li"), a = tag("a", "", f.t);
      a.href = link(f);
      f.li = li;
      li.append(a);
      if (f.next) { li.append(tag("small", "nx", NEXT)); }
      li.append(date(f));
      return li;
    }));

    // A row has its whole title in a tooltip only when the row cuts it off.
    function tips() {
      if (root.getAttribute("data-as") !== "list") { return; }
      var cut = all("a", list).map(function (a) { return a.scrollWidth > a.clientWidth; });
      all("a", list).forEach(function (a, i) { if (cut[i]) { a.setAttribute("data-tip", a.textContent); } else { a.removeAttribute("data-tip"); } });
    }

    var hits = features;
    function find() {
      var q = input.value.trim(), asked = ask(q);
      if (!q) { hits = features; } else {
        features.forEach(function (f) { f.w = worth(f, asked); });
        hits = features.filter(function (f) { return f.w; }).sort(function (a, b) { return b.w - a.w; });
      }
      features.forEach(function (f) { f.li.hidden = hits.indexOf(f) < 0; });
      $(".find-n", root).textContent = (q ? hits.length + " of " : "") + total + " features";
      root.classList.toggle("none", !hits.length);
      $(".find-0", root).hidden = !!hits.length;
      if (!hits.length) { $(".find-0 p", root).textContent = "Nothing matches “" + q + "”. Try fewer or other words."; }
      at = 0;
      draw();
      tips();
    }
    function draw() {
      var f = hits[at], box = $(".car-s", root); if (!f) { return; }
      var t = tag("div", "car-t"), a = tag("a", "go", "Read more");
      a.href = link(f);
      a.setAttribute("aria-label", "Read more about " + f.t);
      var when = tag("div", "car-w");
      when.append(date(f));
      if (f.next) { when.append(tag("small", "nx", NEXT)); }
      t.append(tag("h3", "", f.t), tag("p", "", f.d), when, a);
      box.replaceChildren(t);
      box.classList.toggle("words", !f.p);
      if (f.p) {
        var m = tag("div", "car-m"), c = picture(f.p, "Capture of " + f.t);
        c.style.setProperty("--w", f.p.w);
        c.style.setProperty("--r", f.p.w / f.p.h);
        m.append(c);
        box.append(m);
      }
      $(".car-p", root).textContent = at + 1 + " of " + hits.length;
      $("[data-slide=prev]", root).disabled = at === 0;
      $("[data-slide=next]", root).disabled = at === hits.length - 1;
      Mullion.formatDates(box);
    }
    function step(d) {
      var had = document.activeElement;
      at = Math.max(0, Math.min(hits.length - 1, at + d));
      draw();
      // At either end a button goes dead, and the focus it had moves to the other.
      if (had && had.disabled) { ($("[data-slide]:not(:disabled)", root) || $(".car-t .go", root)).focus({ preventScroll: true }); }
    }

    input.addEventListener("input", find);
    root.addEventListener("click", function (e) {
      var b = up(e, "[data-slide]");
      if (b) { b.focus({ preventScroll: true }); step(b.getAttribute("data-slide") === "next" ? 1 : -1); } else if (up(e, "[data-find-clear]")) { input.value = ""; find(); input.focus(); }
    });
    root.addEventListener("change", function (e) { if (e.target.name === "find-as") { root.setAttribute("data-as", e.target.value); tips(); } });
    root.addEventListener("keydown", function (e) {
      if (up(e, ".car") && (e.key === "ArrowLeft" || e.key === "ArrowRight")) { e.preventDefault(); step(e.key === "ArrowRight" ? 1 : -1); }
    });
    addEventListener("resize", tips);
    find();
    Mullion.formatDates(list);
  }

  // Links to parts of the home page as it was before still lead somewhere.
  if (finder && /^#(index-|recent-|groups-|feature-index)/.test(location.hash)) { document.getElementById("find").scrollIntoView(); }
  else if (finder && location.hash === "#download-title") { scrollTo(0, 0); }
  else if (finder && location.hash === "#upstream-title") { location.replace(BASE + "about.html"); }

  // ---------------------------------------------------------------- counts from upstream.html
  // The issues Mullion answers are listed in that page and nowhere else, so
  // their number and date are read from it. Until then their room is kept,
  // and if they can't be had, the sentence without numbers shows.
  if ($("[data-up]")) {
    fetch(BASE + "upstream.html").then(function (r) { if (!r.ok) { throw r.status; } return r.text(); }).then(function (page) {
      var open = new Function("return " + /var OPEN = (\[[\s\S]*?\n {2}\]);/.exec(page)[1])();
      var val = { open: open.length, full: open.filter(function (x) { return x.full; }).length, date: /States as of (\d{4}-\d\d-\d\d)/.exec(page)[1] };
      all("[data-up]").forEach(function (n) { n.textContent = val[n.getAttribute("data-up")]; n.classList.remove("wait"); });
    }).catch(function () {
      all("[data-up-text]").forEach(function (n) { n.hidden = !n.hidden; });
    });
  }

  // ---------------------------------------------------------------- compare
  // The rows are the page's own <article>s; the list and the details are built
  // from them. The group and the feature are in the address.
  var rows = $(".cr");
  if (rows) { startCompare(rows); }

  function startCompare(rows) {
    var WT = "Windows Terminal", bar = $(".cg"), box = $(".cw"), list = $(".cw-l"), pane = $(".cw-d");
    var L = [], groups = all(".cr-g", rows).map(function (s) { return { id: s.getAttribute("data-g"), name: $("h2", s).textContent, el: s }; });

    groups.forEach(function (g) {
      var sec = tag("section"), h = tag("h2", "", g.name), ul = tag("ul");
      sec.setAttribute("aria-labelledby", h.id = "cg-" + g.id);
      all("article", g.el).forEach(function (a) {
        var dd = all("dd", a), c = $(".cr-c", a), li = tag("li"), b = tag("button", "", $("h3", a).textContent);
        var d = {
          id: a.getAttribute("data-id"), g: g.id, t: b.textContent, a: dd[0].textContent, z: dd[1].textContent, href: $(".go", a).href,
          k: a.getAttribute("data-kind"), s: a.getAttribute("data-bar"), p: JSON.parse(a.getAttribute("data-pics") || "null"), c: c ? c.textContent : "", b: b, next: !!$(".nx", a)
        };
        b.type = "button";
        b.setAttribute("data-row", d.id);
        L.push(d);
        li.append(b);
        ul.append(li);
      });
      g.sec = sec;
      g.n = ul.children.length;
      sec.append(h, ul);
      list.append(sec);
    });
    [{ id: "all", name: "All", n: L.length }].concat(groups).forEach(function (g) {
      var l = tag("label"), i = tag("input"), s = tag("span", "", g.name + " ");
      i.type = "radio"; i.name = "group"; i.value = g.id;
      s.append(tag("i", "", String(g.n)));
      l.append(i, s);
      bar.append(l);
    });

    var group = "all", feature = "";
    function read() {
      var q = new URLSearchParams(location.search), g = q.get("group"), f = q.get("feature");
      group = groups.some(function (x) { return x.id === g; }) ? g : "all";
      feature = inGroup().some(function (d) { return d.id === f; }) ? f : "";
    }
    function write(push, state) {
      var q = new URLSearchParams(location.search);
      if (group === "all") { q.delete("group"); } else { q.set("group", group); }
      if (feature) { q.set("feature", feature); } else { q.delete("feature"); }
      q = q.toString();
      history[push ? "pushState" : "replaceState"](state || null, "", location.pathname + (q ? "?" + q : ""));
    }
    function inGroup() { return L.filter(function (d) { return group === "all" || d.g === group; }); }
    // Narrow: the list and the details take turns, and nothing is picked until
    // a row is pressed.
    function narrow() { return getComputedStyle(box).getPropertyValue("--turns").trim() === "1"; }

    function frame(p, who, cap, cls) { var f = tag("div", "cv-f" + (cls ? " " + cls : "")); f.append(picture(p, who + ". " + cap)); f.style.maxWidth = p.w + "px"; return f; }

    function details(d) {
      var art = tag("article", "cv"), back = tag("button", "btn btn-secondary btn-sm cv-back", "All features"), two = tag("div", "cv-2" + (d.k === "side" ? " cv-s" : ""));
      var press = d.k === "bar" || d.k === "flip";
      back.type = "button";
      back.setAttribute("data-back", "");
      [[WT, d.a, 0], ["Mullion", d.z, 1]].forEach(function (x) {
        var col = tag("div", x[2] ? "mine" : ""), h = tag("h3"), b = tag(press ? "button" : "span", "", x[0]);
        if (press) {
          b.type = "button";
          if (d.k === "bar") { b.setAttribute("data-end", x[2] ? "0" : "100"); }
          else { b.setAttribute("data-flip", x[2]); b.setAttribute("aria-pressed", String(!!x[2])); }
        }
        h.append(b);
        col.append(h, tag("p", "", x[1]));
        if (d.k === "side") { col.append(frame(d.p[x[2]], x[0], d.c)); }
        two.append(col);
      });
      art.append(back, tag("h2", "", d.t));
      if (d.next) { art.append(tag("small", "nx", NEXT)); }
      art.append(two);
      if (d.k === "side") { art.append(tag("p", "cv-c", d.c)); }
      if (d.k && d.k !== "side") {
        var fig = tag("figure", "cv-p"), p = d.p[d.p.length - 1], ar = p.w / p.h;
        if (d.k === "bar") {
          var s = tag("div", "cmp-st"), u = tag("div", "cmp-l up"), m = tag("div", "cmp-l mu"), grip = tag("div", "cmp-bar");
          s.style.setProperty("--split", d.s + "%");
          u.append(picture(d.p[0], WT + ". " + d.c));
          m.append(picture(p, "Mullion. " + d.c));
          grip.tabIndex = 0;
          [["role", "slider"], ["aria-label", "Bar between Windows Terminal and Mullion"], ["aria-valuemin", "0"], ["aria-valuemax", "100"], ["aria-valuenow", d.s], ["aria-valuetext", d.s + "% Windows Terminal"]].forEach(function (a) { grip.setAttribute(a[0], a[1]); });
          grip.append(tag("i"));
          s.append(u, m, grip);
          fig.append(s);
        } else if (d.k === "flip") {
          var w = tag("div", "cv-w");
          w.append(frame(d.p[0], WT, d.c, "cv-a"), frame(p, "Mullion", d.c, "cv-z"));
          fig.append(w);
          ar = Math.min(ar, d.p[0].w / d.p[0].h);
        } else { fig.append(frame(p, "Mullion", d.c)); }
        fig.firstChild.style.maxWidth = "min(100%, " + Math.round(Math.min(p.w, 330 * ar)) + "px)";
        fig.append(tag("figcaption", "", d.c + (d.k === "bar" ? " Drag the bar, or press a name." : d.k === "flip" ? " Press a name to switch." : "")));
        art.append(fig);
      }
      var go = tag("a", "go", "Read more");
      go.href = d.href;
      go.setAttribute("aria-label", "Read more: " + d.t);
      art.append(go);
      return art;
    }

    var shown = null;
    function draw() {
      var g = inGroup(), n = narrow(), d = g.filter(function (x) { return x.id === feature; })[0], sel = d || (n ? null : g[0]);
      all("input", bar).forEach(function (i) { i.checked = i.value === group; });
      groups.forEach(function (x) { x.sec.hidden = group !== "all" && x.id !== group; });
      L.forEach(function (x) {
        if (x === sel) { x.b.setAttribute("aria-current", "true"); } else { x.b.removeAttribute("aria-current"); }
        x.b.tabIndex = x === (sel || g[0]) ? 0 : -1;
      });
      box.setAttribute("data-show", d ? "one" : "list");
      if (shown !== sel) {
        shown = sel;
        pane.replaceChildren();
        pane.scrollTop = 0;
        if (sel) { pane.append(details(sel)); }
      }
    }
    // The picked row in sight, without moving the page.
    function reveal() {
      var b = $("[aria-current]", list); if (!b || !list.offsetHeight) { return; }
      var z = list.getBoundingClientRect(), q = b.getBoundingClientRect();
      if (q.top < z.top + 40) { list.scrollTop -= z.top + 40 - q.top; } else if (q.bottom > z.bottom - 8) { list.scrollTop += q.bottom - z.bottom + 8; }
    }
    function toList(was) {
      var d = L.filter(function (x) { return x.id === was; })[0];
      if (d) { d.b.focus({ preventScroll: true }); d.b.scrollIntoView({ block: "center", behavior: "instant" }); }
    }

    // A press can be taken back with Back; arrow keys pass over many rows, so
    // they leave one step behind them, not one each.
    var keyed = false;
    addEventListener("keydown", function () { keyed = true; }, true);
    addEventListener("pointerdown", function () { keyed = false; }, true);

    bar.addEventListener("change", function (e) {
      group = e.target.value;
      if (narrow() || !inGroup().some(function (d) { return d.id === feature; })) { feature = ""; }
      list.scrollTop = 0;
      write(!keyed);
      draw();
      reveal();
    });
    list.addEventListener("click", function (e) {
      var b = up(e, "[data-row]"); if (!b) { return; }
      var was = feature;
      feature = b.getAttribute("data-row");
      if (feature !== was) { write(true, { fromList: !was }); }
      draw();
      reveal();
      if (narrow()) { $("[data-back]", pane).focus({ preventScroll: true }); box.scrollIntoView({ block: "start", behavior: "instant" }); }
    });
    list.addEventListener("keydown", function (e) {
      var b = up(e, "[data-row]"); if (!b) { return; }
      var l = inGroup(), i = l.indexOf(L.filter(function (d) { return d.b === b; })[0]);
      var j = { ArrowDown: i + 1, ArrowUp: i - 1, Home: 0, End: l.length - 1 }[e.key]; if (j === undefined) { return; }
      e.preventDefault();
      var d = l[Math.max(0, Math.min(l.length - 1, j))], n = narrow();
      if (!n) { feature = d.id; write(false); draw(); reveal(); }
      d.b.focus({ preventScroll: !n });
    });
    pane.addEventListener("click", function (e) {
      var b;
      if (up(e, "[data-back]")) {
        // Back to the list the reader came from, or to it afresh.
        if (history.state && history.state.fromList) { history.back(); return; }
        var was = feature;
        feature = "";
        write(false);
        draw();
        toList(was);
      } else if ((b = up(e, "[data-flip]"))) {
        $(".cv", pane).classList.toggle("was", b.getAttribute("data-flip") === "0");
        all("[data-flip]", pane).forEach(function (x) { x.setAttribute("aria-pressed", String(x === b)); });
      } else if ((b = up(e, "[data-end]"))) { setBar($(".cmp-st", pane), +b.getAttribute("data-end"), true); }
    });

    // The bar: drag it, press anywhere on the picture with a mouse, or use the keys.
    function setBar(st, v, glide) {
      var b = $(".cmp-bar", st);
      v = Math.max(0, Math.min(100, v));
      st.classList.toggle("glide", !!glide);
      st.style.setProperty("--split", v + "%");
      b.setAttribute("aria-valuenow", String(Math.round(v)));
      b.setAttribute("aria-valuetext", v < 1 ? "All Mullion" : v > 99 ? "All Windows Terminal" : Math.round(v) + "% Windows Terminal");
    }
    var drag = null;
    function move(e) {
      if (!drag || e.pointerId !== drag.id) { return; }
      var r = drag.st.getBoundingClientRect();
      setBar(drag.st, (e.clientX - r.left) / r.width * 100, false);
    }
    pane.addEventListener("pointerdown", function (e) {
      var st = up(e, ".cmp-st"), b = up(e, ".cmp-bar"); if (!st || e.button || e.pointerType !== "mouse" && !b) { return; }
      drag = { st: st, id: e.pointerId };
      e.preventDefault();
      if (!b) { b = $(".cmp-bar", st); move(e); }
      b.setPointerCapture(e.pointerId);
      b.focus({ preventScroll: true });
    });
    pane.addEventListener("pointermove", move);
    ["pointerup", "pointercancel"].forEach(function (n) { pane.addEventListener(n, function () { drag = null; }); });
    pane.addEventListener("keydown", function (e) {
      var b = up(e, ".cmp-bar"); if (!b) { return; }
      var now = +b.getAttribute("aria-valuenow"), s = e.shiftKey ? 10 : 2;
      var to = { ArrowLeft: now - s, ArrowDown: now - s, ArrowRight: now + s, ArrowUp: now + s, Home: 0, End: 100 }[e.key];
      if (to !== undefined) { e.preventDefault(); setBar(b.closest(".cmp-st"), to, false); }
    });

    addEventListener("popstate", function () {
      var was = feature;
      read();
      draw();
      reveal();
      if (was && !feature && narrow()) { toList(was); }
    });
    addEventListener("resize", draw);
    read();
    draw();
    reveal();
  }
})();
