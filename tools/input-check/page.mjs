// node page.mjs <port> <log file>: pages that write down what happens to them.
import { createServer } from 'node:http';
import { appendFileSync, writeFileSync } from 'node:fs';

const [port, log] = process.argv.slice(2);
writeFileSync(log, '');

const script = () => {
    const say = what => navigator.sendBeacon('/log', JSON.stringify({ page: document.title, at: performance.timeOrigin + performance.now(), ...what }));
    addEventListener('load', () => {
        const middle = element => { const r = element.getBoundingClientRect(); return [element.id, [r.x + r.width / 2, r.y + r.height / 2]]; };
        say({ event: 'rects', dpr: devicePixelRatio, w: innerWidth, h: innerHeight, of: Object.fromEntries([...document.querySelectorAll('[id]')].map(middle)) });
    });
    addEventListener('keydown', e => say({ event: 'key', key: e.key }));
    addEventListener('mousedown', e => say({ event: 'mouse', button: e.button, x: e.clientX, y: e.clientY }));
    addEventListener('input', e => say({ event: 'input', value: e.target.value }));
    addEventListener('scroll', () => say({ event: 'scroll', top: scrollY }));
    for (const event of ['focus', 'blur']) {
        addEventListener(event, () => say({ event }));
    }
    for (const event of ['compositionstart', 'compositionupdate', 'compositionend']) {
        addEventListener(event, e => say({ event, data: e.data }));
    }
};
const page = (title, body) => `<!doctype html><meta charset="utf-8"><title>${title}</title>
<style>:root { color-scheme: light dark } body { font: 18px "Segoe UI"; padding: 32px }</style>
<h1>${title}</h1>${body}<script>(${script})()</script>`;
const pages = {
    '/form': page('Form', `<p><a id="next" href="/second">Second page</a></p>
<p><select id="list"><option>One<option>Two<option>Three</select></p><p><input id="text"></p>`),
    '/second': page('Second page', ''),
    // It tries to take the keyboard, and is longer than it is shown.
    '/inline': page('Inline', `<p><input id="text" autofocus></p><p><a id="out" href="/second" target="_blank">A link out</a></p><p style="height: 900px"></p>
<script>setInterval(() => { if (!window.tried || tried < 5) { window.tried = (window.tried ?? 0) + 1; text.focus(); } }, 300)</script>`),
    '/typing': page('Typing', '<textarea rows="4" cols="40" autofocus></textarea>'),
};

createServer((request, response) => {
    if (request.url === '/log') {
        let text = '';
        request.on('data', part => { text += part; }).on('end', () => { appendFileSync(log, `${text}\n`); response.end(); });
        return;
    }
    const found = pages[request.url];
    response.writeHead(found ? 200 : 404, { 'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-store' }).end(found ?? 'Not here');
}).listen(Number(port), '127.0.0.1');
