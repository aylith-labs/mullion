#!/usr/bin/env node
// Shows a web page or a file between the lines of the terminal's output:
//
//   node place.mjs <file or address> [options]
//
// It asks the terminal whether it can, prints a line of text that stands in for the content,
// and then places it. A terminal that can't shows the line. One file, nothing to install,
// Node 20 or newer (24 or newer on Windows).
//
// It speaks the rich placement protocol, version 0. That is a draft and may change.
import { randomBytes } from 'node:crypto';
import { closeSync, openSync, readFileSync, readSync, statSync } from 'node:fs';
import { hostname } from 'node:os';
import { basename, extname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const TYPES = {
  '.html': 'text/html', '.htm': 'text/html', '.pdf': 'application/pdf', '.svg': 'image/svg+xml',
  '.mp4': 'video/mp4', '.m4v': 'video/mp4', '.webm': 'video/webm',
  '.glb': 'model/gltf-binary', '.obj': 'model/obj', '.stl': 'model/stl',
};
const WORDS = {
  'text/html': 'page', 'application/pdf': 'PDF', 'image/svg+xml': 'drawing', 'video/mp4': 'video', 'video/webm': 'video',
  'model/gltf-binary': '3D model', 'model/obj': '3D model', 'model/stl': '3D model',
};
const HELP = `Shows a web page or a file between the lines of the terminal's output.

  node place.mjs <file or address> [options]

  --rows <n>      height in lines (default: 20, less in a small window)
  --cols <n>      width in columns (default: 80, less in a small window)
  --title <text>  a short name for it
  --png <file>    a picture of it, for terminals that can only show pictures
  --type <type>   the media type, when the file name doesn't tell
  --probe         say what the terminal can show, and how fast it answered
  --verbose       say what the terminal answered

Files: ${Object.keys(TYPES).join(' ')}
Ends with 0 when the terminal took it, 2 when only the text is there, 1 after a mistake.
`;

const QUIET_AFTER_DA1 = 250, GIVE_UP = 2000; // milliseconds, section 4
const CHUNK = 3000; // bytes, 4000 in base64
const ID = '[0-9a-f]{32}';

// ---- What is said to the terminal, and what comes back ----------------------

const message = (verb, keys = {}, data) =>
  `\x1b]6473;0;${verb}${Object.entries(keys).filter(([, v]) => v !== undefined).map(([k, v]) => `;${k}=${v}`).join('')}${data === undefined ? '' : `:${data}`}\x1b\\`;

// Takes the answers out of whatever else is typed meanwhile.
export function readAnswers(text) {
  const answers = [];
  const pattern = /\x1bP6473z0;([a-z])((?:;[a-z]{1,8}=[A-Za-z0-9.,_+/-]+)*)\x1b\\|\x1b\[\?([0-9;]*)c|\x1b\[(\d+);(\d+)R/g;
  let end = 0;
  for (const m of text.matchAll(pattern)) {
    end = m.index + m[0].length;
    if (m[1]) answers.push({ verb: m[1], ...Object.fromEntries(m[2].split(';').slice(1).map((p) => p.split(/=(.*)/s).slice(0, 2))) });
    else if (m[3] !== undefined) answers.push({ verb: 'DA1' });
    else answers.push({ verb: 'CPR', row: Number(m[4]), column: Number(m[5]) });
  }
  return { answers, rest: text.slice(end).slice(-4200) };
}

class Terminal {
  constructor(input, output) {
    Object.assign(this, { input, output, queue: [], waiting: null, text: '', rest: '' });
    this.onData = (data) => {
      const { answers, rest } = readAnswers(this.rest + data.toString('latin1'));
      this.rest = rest;
      for (const a of answers) { a.at = performance.now(); this.queue.push(a); }
      if (this.queue.length && this.waiting) this.waiting();
    };
  }

  open() {
    this.input.setRawMode?.(true);
    this.input.on('data', this.onData);
    this.input.resume();
  }

  close() {
    this.input.off('data', this.onData);
    this.input.setRawMode?.(false);
    this.input.pause();
  }

  // Waits for the other side to take it, so that reading goes on while a large file is sent.
  write(text) {
    return new Promise((done, failed) => this.output.write(text, 'latin1', (e) => (e ? failed(e) : done())));
  }

  print(text) {
    return new Promise((done, failed) => this.output.write(text, 'utf8', (e) => (e ? failed(e) : done())));
  }

  // The next answer, or nothing when `until` has come.
  async next(until) {
    while (!this.queue.length) {
      const left = until - performance.now();
      if (left <= 0) return null;
      await new Promise((done) => {
        const timer = setTimeout(done, left);
        this.waiting = () => { clearTimeout(timer); done(); };
      });
      this.waiting = null;
    }
    return this.queue.shift();
  }
}

// Section 4. The answer to DA1 is the clock: a console layer may answer that one itself.
async function probe(terminal) {
  const start = performance.now();
  await terminal.write(`${message('q')}\x1b[c`);
  let until = start + GIVE_UP, da1 = null;
  for (let a; (a = await terminal.next(until));) {
    if (a.verb === 'DA1') { da1 ??= a.at - start; until = Math.min(until, a.at + QUIET_AFTER_DA1); }
    if (a.verb !== 'q') continue;
    return { supported: (a.v ?? '').split(',').includes('0') && !!a.t, types: (a.t ?? '').split(',').filter(Boolean), most: Number(a.b ?? 0), answered: a.at - start, da1 };
  }
  return { supported: false, types: [], most: 0, answered: null, da1 };
}

// ---- Sending the content ----------------------------------------------------

function* chunks(meta, body, png) {
  const parts = [['meta', meta], ['body', body], ['png', png]].filter(([, b]) => b?.length);
  const all = parts.flatMap(([s, b]) => Array.from({ length: Math.ceil(b.length / CHUNK) }, (_, i) => [s, b.subarray(i * CHUNK, (i + 1) * CHUNK)]));
  for (const [n, [s, b]] of all.entries()) yield { n, s, m: n < all.length - 1 ? 1 : undefined, data: b };
}

// Section 5. Every chunk asks for an answer, and only trouble and the end give one.
async function register(terminal, id, meta, body, png) {
  const all = [...chunks(meta, body, png)];
  let n = 0, asked = 0, missing = 0, silent = 0;
  for (let tries = 0; tries < 200; tries++) {
    for (; n < all.length; n++) {
      const { data, ...keys } = all[n];
      await terminal.write(message('r', { i: id, ...keys, a: 1 }, data.toString('base64')));
      const early = terminal.queue.find((a) => a.verb === 'r' && a.i === id);
      if (early) break;
    }
    // A lost last chunk leaves no trace, so this comes after it: answers keep their order.
    await terminal.write(message('q'));
    asked++;
    for (let a; ;) {
      a = await terminal.next(performance.now() + 15000);
      if (!a) return { e: 'nothing came back' };
      if (a.verb === 'q' && --asked === 0) {
        // Most likely the last one got lost. If it isn't that, the one that was missing got
        // lost once more: a host says so only once. What it has already, it ignores.
        n = silent++ % 2 ? missing : all.length - 1;
        break;
      }
      if (a.verb !== 'r' || a.i !== id) continue;
      if (a.e !== 'ELOST') return a;
      n = missing = Number(a.n);
      silent = 0;
      if (!(n < all.length)) return { e: 'an answer that makes no sense' };
      break;
    }
  }
  return { e: 'too many pieces got lost' };
}

// ---- What is shown ----------------------------------------------------------

const machine = () => hostname().toLowerCase().replace(/[^a-z0-9._-]/g, '-').replace(/^[^a-z0-9]+|[^a-z0-9]+$/g, '') || 'unknown';
const plain = (s, max) => [...s.replace(/[\t-\r\u0085\u2028\u2029]/g, ' ').replace(/[\p{Cc}\p{Cf}]/gu, '').replace(/ +/g, ' ').trim()].slice(0, max).join('');
const widthOf = (s) => [...s].reduce((n, c) => n + (c.codePointAt(0) >= 0x1100 ? 2 : 1), 0); // near enough for a name
const sizeOf = (n) => (n < 1000 ? `${n} bytes` : n < 1e6 ? `${(n / 1e3).toFixed(0)} KB` : `${(n / 1e6).toFixed(1)} MB`);

export function describe(what, { type, title, png } = {}) {
  const host = machine();
  const picture = png ? readFileSync(png) : undefined;
  if (/^https?:\/\//i.test(what)) {
    const url = new URL(what).href; // also turns letters outside ASCII into ASCII
    const name = title ? plain(title, 128) : undefined;
    return { meta: { type: 'url', text: plain(name ? `${name}: ${url}` : url, 1024), host, url, title: name, png: picture?.length }, png: picture };
  }
  if (/^[a-z][a-z0-9+.-]+:/i.test(what) && !/^[a-z]:[\\/]/i.test(what) && !/^file:/i.test(what)) throw new Error(`Only http and https addresses can be shown, not ${what}`);
  const path = /^file:/i.test(what) ? fileURLToPath(what) : what;
  const found = type ?? TYPES[extname(path).toLowerCase()];
  if (!found) throw new Error(`Nothing shows files like ${basename(path)}. Add --type if you know what it is.`);
  const { size } = statSync(path);
  if (!size) throw new Error(`${basename(path)} is empty`);
  const name = plain(title ?? basename(path), 128) || 'file';
  return { path, meta: { type: found, text: plain(`${name} (${WORDS[found] ?? found}, ${sizeOf(size)})`, 1024), host, title: name, size, png: picture?.length }, png: picture };
}

function readWhole(path, size) {
  const file = openSync(path, 'r');
  try {
    const body = Buffer.alloc(size);
    for (let at = 0; at < size;) {
      const got = readSync(file, body, at, size - at, at);
      if (!got) throw new Error('The file got shorter while it was read');
      at += got;
    }
    return body;
  } finally { closeSync(file); }
}

function readOptions(args) {
  const o = {};
  const values = new Set(['rows', 'cols', 'title', 'png', 'type']);
  for (let i = 0; i < args.length; i++) {
    const name = /^--(.+)$/.exec(args[i])?.[1];
    if (!name) { if (o.what !== undefined) throw new Error(`One file or address at a time, and ${args[i]} is a second one`); o.what = args[i]; } else if (values.has(name)) {
      if (args[++i] === undefined) throw new Error(`--${name} needs a value`);
      o[name] = args[i];
    } else if (['probe', 'verbose', 'help'].includes(name)) o[name] = true;
    else throw new Error(`There is no option --${name}`);
  }
  for (const [k, max] of [['rows', 200], ['cols', 400]]) {
    if (o[k] === undefined) continue;
    o[k] = Number(o[k]);
    if (!Number.isInteger(o[k]) || o[k] < 1 || o[k] > max) throw new Error(`--${k} is a whole number from 1 to ${max}`);
  }
  return o;
}

// The same work for the command line and for a test that brings its own streams.
export async function place(options, input = process.stdin, output = process.stdout, log = (s) => process.stderr.write(`${s}\n`)) {
  const say = (s) => { if (options.verbose) log(s); };
  const tty = input.isTTY && output.isTTY;
  const item = options.probe ? null : describe(options.what, options);
  const terminal = new Terminal(input, output);
  if (!tty) {
    if (options.probe) { log('This is not a terminal.'); return 2; }
    await terminal.print(`${item.meta.text}\n`);
    return 2;
  }

  terminal.open();
  try {
    const can = await probe(terminal);
    const time = (ms) => (ms === null ? 'never' : `after ${ms.toFixed(1)} ms`);
    say(`The terminal answered ${time(can.answered)}, and the standard question ${time(can.da1)}.`);
    if (options.probe) {
      await terminal.print(`${can.supported ? `Shows: ${can.types.join(', ')}\r\nLargest file: ${sizeOf(can.most)}` : 'Shows no pages'}\r\nAnswered ${time(can.answered)}, the standard question ${time(can.da1)}\r\n`);
      return can.supported ? 0 : 2;
    }

    const { meta } = item;
    const why = !can.supported ? 'The terminal shows no pages.' :
      !can.types.includes(meta.type) ? `The terminal doesn't show ${meta.type}.` :
      meta.size > can.most ? `The terminal takes at most ${sizeOf(can.most)}.` : null;
    if (why) {
      say(why);
      await terminal.print(`${meta.text}\r\n`);
      return 2;
    }

    // The text, then empty lines to make the room, and the cursor below it all.
    const rows = Math.max(1, Math.min(options.rows ?? 20, (output.rows ?? 24) - 2));
    const cols = Math.max(1, Math.min(options.cols ?? 80, output.columns ?? 80));
    const wide = output.columns ?? 80;
    const fallback = widthOf(meta.text) <= wide * rows ? meta.text : [...meta.text].slice(0, (wide * rows) / 2).join('');
    const used = Math.ceil(widthOf(fallback) / wide);
    await terminal.print(`${fallback}${'\r\n'.repeat(Math.max(1, rows - used + 1))}`);
    // Where that is. A console layer may let a request overtake the text before it, so the
    // place is given in numbers, and only after the text had the time to get there.
    await terminal.write('\x1b[6n');
    let here = null;
    for (const until = performance.now() + GIVE_UP; !here;) {
      const a = await terminal.next(until);
      if (!a) break;
      if (a.verb === 'CPR') here = a;
    }
    if (!here) { say('The terminal does not say where the cursor is.'); return 2; }

    const id = randomBytes(16).toString('hex');
    const sent = await register(terminal, id, Buffer.from(JSON.stringify(meta), 'utf8'), item.path ? readWhole(item.path, meta.size) : undefined, item.png);
    if (sent.e !== 'ok') { log(`The terminal didn't take it: ${sent.e}`); return 2; }

    await terminal.write(message('p', { i: id, r: rows, c: cols, y: Math.max(1, here.row - rows), x: 1, a: 1 }));
    for (const until = performance.now() + GIVE_UP; ;) {
      const a = await terminal.next(until);
      if (!a) { log('The terminal took it, and did not say whether it shows it.'); return 2; }
      if (a.verb !== 'p' || a.i !== id) continue;
      if (a.e !== 'ok') {
        log(a.e === 'EROUTE' ? 'That address is on another machine, and this terminal has no way to it.' : `The terminal didn't show it: ${a.e}`);
        return 2;
      }
      say(`On screen now: ${{ live: 'the page', wait: 'a question', png: 'the picture', text: 'the text' }[a.s] ?? a.s}. Its id is ${id}.`);
      return 0;
    }
  } finally {
    // What comes late is swallowed here, and not by the shell.
    await new Promise((done) => setTimeout(done, 30));
    terminal.close();
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  try {
    const options = readOptions(process.argv.slice(2));
    if (options.help || (!options.what && !options.probe)) process.stdout.write(HELP);
    else process.exitCode = await place(options);
  } catch (e) {
    process.stderr.write(`${e.message}\n`);
    process.exitCode = 1;
  }
}

// Kept for tests.
export { ID, chunks, message, probe, Terminal };
