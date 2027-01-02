#!/usr/bin/env node
// Checks tools/place.mjs without a terminal: `node tools/test-place.mjs [folder with check.mjs]`.
// The `detect` vectors of the protocol always run. With the folder of the protocol's own
// reference host, whole files are sent to it too, over a line that loses pieces.
import { readFileSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { hostname, tmpdir } from 'node:os';
import { join } from 'node:path';
import { PassThrough } from 'node:stream';
import { pathToFileURL } from 'node:url';
import { Terminal, place, probe } from './place.mjs';

const fixtures = JSON.parse(readFileSync(new URL('../src/cascadia/UnitTests_Control/RichPlacementFixtures.json', import.meta.url), 'utf8'));
let failed = 0;
const check = (what, ok, detail = '') => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}${ok ? '' : ` ${detail}`}`); if (!ok) failed++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

await Promise.all(fixtures.detect.map(async ({ name, events, verdict }) => {
  const input = new PassThrough(), output = new PassThrough();
  output.resume();
  const terminal = new Terminal(input, output);
  terminal.open();
  for (const e of events) setTimeout(() => input.write(e.bytes, 'latin1'), e.at);
  const start = performance.now();
  const { supported } = await probe(terminal);
  const took = performance.now() - start;
  terminal.close();
  check(`detect: ${name}`, supported === verdict.supported && took > verdict.at - 20 && took < verdict.at + 120, `${supported} after ${took.toFixed(0)} ms`);
}));

const reference = process.argv[2];
if (reference) {
  const folder = mkdtempSync(join(tmpdir(), 'place-'));
  try {
    const source = readFileSync(join(reference, 'check.mjs'), 'utf8').split('// ---- Run the fixtures')[0]
      .replace(/new URL\(name, import\.meta\.url\)/, `new URL(name, ${JSON.stringify(pathToFileURL(join(reference, 'x')).href)})`);
    writeFileSync(join(folder, 'host.mjs'), `${source}\nexport { Host };\n`);
    const { Host } = await import(pathToFileURL(join(folder, 'host.mjs')).href);
    const pdf = join(folder, 'large.pdf'), page = join(folder, 'page.html'), empty = join(folder, 'notes.txt');
    writeFileSync(pdf, Buffer.alloc(200_000, '%PDF-1.7 '));
    writeFileSync(page, '<h1>Hello</h1>');
    writeFileSync(empty, 'x');

    // Everything the program writes goes to the host; `lose` may drop one message on the way.
    const run = async (options, { lose = () => false, ...settings } = {}) => {
      const input = new PassThrough(), output = new PassThrough(), host = new Host({ rows: 30, cols: 100, ...settings }), said = [];
      Object.assign(input, { isTTY: true }); Object.assign(output, { isTTY: true, rows: 30, columns: 100 });
      let count = 0;
      output.on('data', (d) => {
        const text = d.toString('latin1').replace(/\x1b\]6473;[^\x1b]*\x1b\\/g, (m) => (lose(m, count++) ? '' : m));
        for (const part of text.split(/(\x1b\[c|\x1b\[6n)/)) {
          if (part === '\x1b[c') host.replies.push('\x1b[?62;22c');
          else if (part === '\x1b[6n') host.replies.push(`\x1b[${host.y + 1};${host.x + 1}R`);
          else host.feed(part);
        }
        for (const r of host.replies.splice(0)) input.write(r, 'latin1');
      });
      const code = await place(options, input, output, (s) => said.push(s));
      return { code, host, said };
    };

    let r = await run({ what: page, rows: 10, cols: 40 });
    check('a page is placed over its text', r.code === 0 && r.host.list()[0]?.top === 0 && r.host.y === 10 && r.host.fallback() === 'cells', JSON.stringify([r.code, r.said, r.host.list()]));
    r = await run({ what: 'http://localhost:3000/' }, { self: hostname().toLowerCase() });
    check('an address is placed', r.code === 0 && [...r.host.regs.values()][0].url === 'http://localhost:3000/');
    r = await run({ what: pdf });
    check('200 KB arrive whole', r.code === 0 && [...r.host.regs.values()][0].size === 200000);
    r = await run({ what: pdf }, { lose: (m, n) => m.includes(';n=7;') && n < 12 });
    check('a piece that is lost twice is sent again', r.code === 0 && r.host.regs.size === 1, JSON.stringify(r.said));
    let lost = 0;
    r = await run({ what: pdf }, { lose: (m) => m.includes(';r;') && !m.includes(';m=1') && lost++ === 0 });
    check('a lost last piece is sent again', r.code === 0 && r.host.regs.size === 1 && lost === 2, JSON.stringify([r.said, lost]));
    let seed = 7;
    r = await run({ what: pdf }, { lose: (m) => m.includes(';r;') && (seed = (seed * 48271) % 2147483647) % 10 === 0 });
    check('a line that loses one in ten still works', r.code === 0 && r.host.regs.size === 1 && r.host.transfers.size === 0, JSON.stringify([r.said, r.host.transfers.size]));
    r = await run({ what: pdf }, { maxBody: 1000 });
    check('a file that is too large leaves its text', r.code === 2 && r.host.text.includes('large.pdf (PDF, 200 KB)') && !r.host.regs.size);
    r = await run({ what: 'http://192.168.1.1/' }, { self: 'another' });
    check('an address nobody has a way to is explained', r.code === 2 && /another machine/.test(r.said.join()), JSON.stringify(r.said));
    r = await run({ what: page }, { types: [] });
    check('a terminal that shows nothing leaves the text', r.code === 2 && r.host.text.includes('page.html'));
    let message = '';
    await place({ what: empty }, { isTTY: true }, { isTTY: true }).catch((e) => { message = e.message; });
    check('a file nothing shows is refused', /notes\.txt/.test(message), message);
  } finally { await sleep(50); rmSync(folder, { recursive: true, force: true }); }
}
process.exit(failed ? 1 : 0);
