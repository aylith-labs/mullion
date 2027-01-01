#!/usr/bin/env node
// Checks mullion.aylith.com (docs/) against the feature blueprint: every
// feature is in the catalogue, documented, shown in both themes, compared with
// upstream, and mapped to the upstream issues it answers. See
// .claude/skills/mullion-feature-showcase/SKILL.md for what each rule is for.
//
//   node tools/check-site.mjs            errors fail; missing before/after
//                                        comparisons are listed as backfill
//   node tools/check-site.mjs --strict   a feature without a comparison fails
//
// Errors are things that are wrong (a broken image path, a settings key the
// code does not have, stats that do not match git). Backfill is work not yet
// done; --strict is for a newly added feature, which may not ship without it.
// Warnings are a feature newer than the release behind the download button that
// the site does not say so of, a release the site has not heard of, and a
// comparison whose pending mark does not match its captures.
import { execFileSync } from "node:child_process";
import { existsSync, readFileSync, readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { measure } from "./png-luma.mjs";

// Theme check thresholds, from the site's own captures: every real dark shot
// measures under 0.40 and every light one at least 0.15 above its dark twin.
const DARK_MAX = 0.5;
const LIGHT_OVER_DARK = 0.15;

// Blur, from the same captures: a real one keeps 0.29 or more of its contrast in
// fine detail, one saved at twice its size or more keeps less than 0.25. A weaker
// enlargement is not noticed here, so look at the picture too.
const DETAIL_MIN = 0.25;
// Sharp, but nothing in it has an edge: a glow on an empty pane.
const NO_EDGES = new Set(["pane-starting-dark.png"]);
// A pair this narrow fits side by side at full size in the page's column.
const SMALL_MAX = 582;

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const DOCS = join(ROOT, "docs");
const strict = process.argv.includes("--strict");
const errors = [];
const backfill = [];
const warnings = [];
const err = (id, msg) => errors.push(`${id}: ${msg}`);

function load(file, name) {
  const window = {};
  // biome-ignore lint/security/noGlobalEval: the site's own data files, by design plain scripts
  eval(readFileSync(join(DOCS, file), "utf8"));
  return window[name];
}
const FEATURES = load("features.js", "FEATURES");
const RELEASE = load("features.js", "RELEASE");
const DETAILS = load("feature-details.js", "FEATURE_DETAILS");

const git = (...args) => execFileSync("git", args, { cwd: ROOT, encoding: "utf8" });
function stats(shas) {
  const files = new Set();
  let ins = 0;
  let del = 0;
  for (const sha of shas) {
    for (const line of git("show", "--numstat", "--format=", sha).split(/\r?\n/)) {
      const m = /^(\d+|-)\t(\d+|-)\t(.+)$/.exec(line);
      if (!m) continue;
      files.add(m[3]);
      if (m[1] !== "-") ins += Number(m[1]);
      if (m[2] !== "-") del += Number(m[2]);
    }
  }
  return { files: files.size, ins, del };
}

// Settings keys the code actually has: MTSMSettings.h and defaults.json name
// nearly all of them; a grep of the settings model catches the rest.
const settingsSource = ["src/cascadia/TerminalSettingsModel"]
  .flatMap((dir) => readdirSync(join(ROOT, dir)).filter((f) => /\.(h|cpp|json|idl)$/.test(f)).map((f) => join(ROOT, dir, f)))
  .map((f) => readFileSync(f, "utf8"))
  .join("\n");

const sizes = new Map();
function measured(file) {
  if (!sizes.has(file)) sizes.set(file, measure(join(DOCS, "media", file)));
  return sizes.get(file);
}
const media = (base) => existsSync(join(DOCS, "media", `${base}`));
const ids = new Set();
for (const f of FEATURES) {
  const id = f.id;
  if (ids.has(id)) err(id, "duplicate id");
  ids.add(id);
  // The page writes one list item per entry, so a plain string becomes one letter per line.
  for (const key of ["notes", "steps", "settings", "media"]) if (DETAILS[id]?.[key] !== undefined && !Array.isArray(DETAILS[id][key])) err(id, `feature-details.js: ${key} has to be a list, [ ... ]`);
  for (const key of ["title", "cat", "catLabel", "dateAdded", "desc"]) if (!f[key]) err(id, `features.js is missing ${key}`);
  if (!["feature", "improvement", "fix"].includes(f.kind)) err(id, `kind "${f.kind}" is not feature, improvement or fix`);
  if (!/^\d{4}-\d{2}-\d{2}$/.test(f.dateAdded ?? "")) err(id, `dateAdded "${f.dateAdded}" is not YYYY-MM-DD`);
  // A hub's page lists other entries, each with commits, media and upstream
  // rows of its own; it carries none of those itself.
  if (f.hub) {
    if (!Array.isArray(f.hub) || f.hub.length === 0) err(id, "hub lists no entries");
    for (const m of f.hub) {
      const member = FEATURES.find((x) => x.id === m);
      if (!member) err(id, `hub lists unknown entry "${m}"`);
      else if (member.hub) err(id, `hub lists another hub, "${m}"`);
    }
    for (const key of ["commits", "files", "ins", "del"]) if (key in f) err(id, `a hub has no ${key}; its entries carry them`);
    if (DETAILS[id]?.media) err(id, "a hub has no media; its entries carry them");
    continue;
  }
  if (!Array.isArray(f.commits) || f.commits.length === 0) err(id, "no commits");
  else {
    let ok = true;
    for (const sha of f.commits) {
      try { git("cat-file", "-e", `${sha}^{commit}`); } catch { err(id, `commit ${sha} does not exist`); ok = false; }
    }
    if (ok) {
      const s = stats(f.commits);
      if (s.files !== f.files || s.ins !== f.ins || s.del !== f.del)
        err(id, `stats say files ${f.files}, +${f.ins} -${f.del}; git says files ${s.files}, +${s.ins} -${s.del} (node tools/feature-stats.mjs ${f.commits.join(" ")})`);
    }
  }

  const d = DETAILS[id];
  if (!d) { err(id, "no feature-details.js entry"); continue; }
  for (const key of ["problem", "how"]) if (!d[key]) err(id, `feature-details.js is missing ${key}`);
  let compares = 0;
  for (const m of d.media ?? []) {
    if (m.kind === "compare") {
      compares++;
      const missing = new Set();
      if ("mode" in m) err(id, `compare ${m.after}: "mode" is gone; mark a pixel-aligned pair aligned: true, or leave it out`);
      for (const side of ["before", "after"])
        for (const theme of ["light", "dark"])
          if (!m[side] || !media(`${m[side]}-${theme}.png`)) {
            missing.add(side);
            backfill.push(`${id}: compare ${side} ${theme} capture media/${m[side]}-${theme}.png not taken yet`);
          }
      // Without the mark the page asks for files that are not there; with a mark
      // that is out of date it leaves out a capture that is.
      const width = missing.has("after") ? null : measured(`${m.after}-light.png`)?.width;
      if (width && !missing.has("before") && (width <= SMALL_MAX) !== (m.small === true))
        err(id, `compare ${m.after} is ${width} pixels wide: ${width <= SMALL_MAX ? "mark it small: true, it needs no choice of views" : "it does not fit as small: true"}`);
      const pending = missing.has("after") ? true : missing.has("before") ? "before" : undefined;
      if (m.pending !== pending) warnings.push(`${id}: compare ${m.after} should ${pending ? `have pending: ${JSON.stringify(pending)}` : "no longer have pending"}`);
    } else if (m.kind === "evidence") {
      // Text evidence is a table in the page, not a file: check its shape.
      if (m.before) compares++;
      const cols = m.columns?.length ?? 0;
      if (!cols) err(id, "evidence has no columns");
      for (const side of ["before", "after"]) {
        const t = m[side];
        if (!t) { if (side === "after") err(id, "evidence has no after table"); continue; }
        if (!t.label || !t.rows?.length) err(id, `evidence ${side} table needs a label and rows`);
        for (const r of t.rows ?? []) if (r.length !== cols) err(id, `evidence ${side} row has ${r.length} cells, not ${cols}: ${JSON.stringify(r)}`);
      }
    } else {
      const ext = m.kind === "video" ? "mp4" : "png";
      const gone = ["light", "dark"].filter((theme) => !media(`${m.base}-${theme}.${ext}`));
      for (const theme of gone) {
        if (m.pending === true) backfill.push(`${id}: media/${m.base}-${theme}.${ext} not taken yet`);
        else err(id, `media/${m.base}-${theme}.${ext} is missing`);
      }
      if (m.pending && !gone.length) warnings.push(`${id}: ${m.base} should no longer have pending`);
    }
    if (!m.caption) err(id, `a media item (${m.base ?? m.after}) has no caption`);
  }
  if (compares === 0) (strict ? errors : backfill).push(`${id}: no before/after comparison with upstream`);
  for (const s of d.settings ?? []) {
    // Keys are declared whole ("hyperlink.tooltipShowDelay"). A profile key
    // documented with its JSON path ("profiles.defaults.colorScheme") and a
    // "key[...]" suffix are trimmed first.
    const key = String(s.key).replace(/^profiles\.(defaults|list\[\])\./, "").replace(/^font\./, "").replace(/\[.*$/, "").trim();
    if (!settingsSource.includes(`"${key}"`)) err(id, `settings key "${s.key}" is not in the settings model`);
  }
}

// What the download does not have yet. A feature none of whose commits are in
// the release has to say so (after), or Home and Compare advertise it as there.
{
  const has = (sha) => { try { git("merge-base", "--is-ancestor", sha, RELEASE); return true; } catch { return false; } };
  let known = true;
  try { git("cat-file", "-e", `${RELEASE}^{commit}`); } catch { known = false; warnings.push(`features.js: RELEASE ${RELEASE} is not a commit here, so nothing newer can be found`); }
  if (known) {
    for (const f of FEATURES) {
      if (!f.commits?.length) continue;
      const newer = !f.commits.some(has);
      if (newer && f.after !== RELEASE) warnings.push(`${f.id}: not in the release ${RELEASE}; add after: "${RELEASE}"`);
      if (!newer && f.after === RELEASE) err(f.id, `after: "${RELEASE}", but that release has it`);
    }
    const latest = git("tag", "-l", "portable-*", "--sort=-creatordate").split(/\r?\n/)[0];
    if (latest && !latest.startsWith(`portable-${RELEASE}`) && has(git("rev-parse", `${latest}^{commit}`).trim()) === false)
      warnings.push(`features.js: RELEASE is ${RELEASE}, but ${latest} is newer; set it, then run node tools/Build-DocsHome.mjs`);
  }
  const compare = readFileSync(join(DOCS, "compare", "windows-terminal.html"), "utf8");
  for (const [, id, body] of compare.matchAll(/<article data-id="([^"]+)"[^>]*>([\s\S]*?)<\/article>/g)) {
    const f = FEATURES.find((x) => x.id === id);
    if ((f?.after === RELEASE) !== body.includes('class="nx"')) err("compare/windows-terminal.html", `${id}: its "In the next release" does not match features.js (node tools/Build-DocsHome.mjs)`);
  }
}

// upstream.html rows point at real features, never at a hub (a row belongs
// on the page of the entry that answers it), and every related issue a row
// lists (rel) has its title and date in RELATED.
const up = readFileSync(join(DOCS, "upstream.html"), "utf8");
const relStart = up.indexOf("var RELATED = {");
const RELATED = relStart < 0 ? {} : eval(`(${up.slice(up.indexOf("{", relStart), up.indexOf("\n  };", relStart) + 4)})`);
const hubs = new Set(FEATURES.filter((f) => f.hub).map((f) => f.id));
for (const name of ["OPEN", "PRS", "CLOSED"]) {
  const start = up.indexOf(`var ${name} = [`);
  if (start < 0) { err("upstream.html", `no ${name} list`); continue; }
  const open = up.indexOf("[", start);
  const rows = eval(up.slice(open, up.indexOf("\n  ];", open) + 4));
  for (const r of rows) {
    if (!ids.has(r.f)) err("upstream.html", `#${r.n} points at unknown feature "${r.f}"`);
    else if (hubs.has(r.f)) err("upstream.html", `#${r.n} points at the hub "${r.f}"; point it at the entry that answers it`);
    for (const n of r.rel ?? []) {
      const i = RELATED[n];
      if (!i?.t || !/^(open|closed)$/.test(i.s ?? "") || !/^\d{4}-\d{2}-\d{2}$/.test(i.d ?? "")) err("upstream.html", `#${r.n} lists related #${n} with no title, state and date in RELATED`);
    }
  }
}

// A capture must look like the theme its name says. One Canary shot whose
// theme had not switched once shipped as a "-dark" image with light pixels.
// A dark capture is mostly dark, and its light twin is clearly lighter; a
// pair whose two files are byte-identical is theme-neutral and passes.
{
  const dir = join(DOCS, "media");
  for (const file of readdirSync(dir).filter((f) => f.endsWith(".png") && !NO_EDGES.has(f))) {
    const detail = measured(file)?.detail;
    if (detail != null && detail < DETAIL_MIN)
      err(`media/${file}`, `is blurred (detail ${detail.toFixed(2)}, captures have ${DETAIL_MIN} or more): it was enlarged before it was saved. Take it again at full size, or draw it from the original icons`);
  }
  for (const file of readdirSync(dir).filter((f) => f.endsWith("-dark.png"))) {
    const base = file.slice(0, -"-dark.png".length);
    const lightFile = `${base}-light.png`;
    const dark = readFileSync(join(dir, file));
    if (existsSync(join(dir, lightFile)) && dark.equals(readFileSync(join(dir, lightFile)))) continue;
    const d = measured(file)?.luma;
    if (d != null && d > DARK_MAX) {
      err(`media/${file}`, `mean luminance ${d.toFixed(2)} is a light image named dark (dark captures are below ${DARK_MAX}); retake it with the Terminal's theme set to dark`);
      continue;
    }
    if (!existsSync(join(dir, lightFile))) continue;
    const l = measured(lightFile)?.luma;
    if (d != null && l != null && l - d < LIGHT_OVER_DARK)
      err(`media/${lightFile}`, `mean luminance ${l.toFixed(2)} is not clearly lighter than its dark twin's ${d.toFixed(2)}; retake it with the Terminal's theme set to light`);
  }
}

// Documentation: mullion.aylith.com/docs and the Settings UI's Documentation
// page show the same files (docs/docs/<id>.md, packaged by
// CascadiaResources.build.items). The site's topic list must match the app's
// order (Documentation.xaml's Tag values) and words (Documentation_Topic*).
{
  const xaml = readFileSync(join(ROOT, "src/cascadia/TerminalSettingsEditor/Documentation.xaml"), "utf8");
  const resw = readFileSync(join(ROOT, "src/cascadia/TerminalSettingsEditor/Resources/en-US/Resources.resw"), "utf8");
  const app = [...xaml.matchAll(/x:Uid="(Documentation_Topic\w+)"[\s\S]*?Tag="([a-z0-9-]+)"/g)].map(([, uid, id]) => {
    const value = (key) => (new RegExp(`<data name="${uid}\\.${key}"[^>]*>\\s*<value>([^<]*)</value>`).exec(resw) ?? [])[1];
    return { id, title: value("Header"), desc: value("Description") };
  });
  const page = readFileSync(join(DOCS, "docs", "index.html"), "utf8");
  const site = [...page.matchAll(/\{ id: "([a-z0-9-]+)", title: "([^"]*)", icon: "[a-z]+",\s*desc: "([^"]*)" \}/g)].map(([, id, title, desc]) => ({ id, title, desc }));
  if (app.length === 0) err("docs", "no topics found in Documentation.xaml");
  if (JSON.stringify(app.map((t) => t.id)) !== JSON.stringify(site.map((t) => t.id)))
    err("docs", `topic order differs: app ${app.map((t) => t.id).join(",")} / site ${site.map((t) => t.id).join(",")}`);
  for (const t of app) {
    const s = site.find((x) => x.id === t.id);
    if (!existsSync(join(DOCS, "docs", `${t.id}.md`))) err("docs", `docs/docs/${t.id}.md is missing (the app shows "not installed")`);
    if (s && (s.title !== t.title || s.desc !== t.desc)) err("docs", `${t.id}: title or description differs from the app's Documentation_Topic strings`);
  }
}

// Every issue number in the site's text is a link. site.js makes them in the
// browser, so what is left to check is that each page loads it and that it knows
// every repository that is named. Markdown is read in other places too (GitHub,
// Mullion's Documentation page), so there each one is written as a link.
{
  const siteJs = readFileSync(join(DOCS, "site.js"), "utf8");
  const code = /\/\/ refs:start([\s\S]*?)\/\/ refs:end/.exec(siteJs)?.[1];
  const findRefs = code ? new Function(`${code}; return findRefs;`)() : null;
  if (!findRefs) err("site.js", "the code between refs:start and refs:end is gone");
  const REF = /[\w./-]*#\d{3,5}(?!\w)/g;
  const text = (html) => html.replace(/<(a|pre|code|kbd|script|style|svg)\b[\s\S]*?<\/\1>/g, " ").replace(/<[^>]*>/g, "\0");
  const check = (where, html) => {
    const t = text(html);
    const found = findRefs?.(t) ?? [];
    for (const m of t.matchAll(REF))
      if (!found.some((r) => r.at <= m.index && r.end >= m.index + m[0].length)) err(where, `${m[0]} would not be a link: add its repository to REPOS in docs/site.js, or write the link`);
  };
  const walk = (id, value) => {
    if (typeof value === "string") check(id, value);
    else if (value && typeof value === "object") for (const v of Object.values(value)) walk(id, v);
  };
  for (const f of FEATURES) { walk(f.id, f.desc); walk(f.id, DETAILS[f.id]); }
  for (const file of readdirSync(DOCS, { recursive: true }).map(String).filter((f) => f.endsWith(".html"))) {
    const html = readFileSync(join(DOCS, file), "utf8");
    if (!/<script src="[^"]*site\.js/.test(html)) err(file, "doesn't load site.js, so its issue numbers are plain text");
    check(file, html);
  }

  const blank = (m) => m.replace(/[^\n]/g, " ");
  const own = ["control-pipe.md", "json-only-settings.md", "link-previews-and-integrations.md", "panes.md", "troubleshooting.md"].map((f) => `doc/${f}`);
  const topics = readdirSync(join(DOCS, "docs")).filter((f) => f.endsWith(".md")).map((f) => `docs/docs/${f}`);
  for (const file of ["README.md", ...own, ...topics]) {
    if (!existsSync(join(ROOT, file))) continue;
    const md = readFileSync(join(ROOT, file), "utf8").replace(/```[\s\S]*?```/g, blank).replace(/`[^`\n]*`/g, blank).replace(/\[[^\]]*\]\([^)]*\)/g, blank).replace(/<[^>]*>/g, blank);
    for (const m of md.matchAll(REF)) err(`${file}:${md.slice(0, m.index).split("\n").length}`, `${m[0]} is plain text; write it as a link`);
  }
}

for (const e of errors) console.log(`ERROR  ${e}`);
for (const w of warnings) console.log(`WARN   ${w}`);
for (const b of backfill) console.log(`TODO   ${b}`);
console.log(`\n${FEATURES.length} features · ${errors.length} errors · ${warnings.length} warnings · ${backfill.length} backfill items`);
process.exit(errors.length ? 1 : 0);
