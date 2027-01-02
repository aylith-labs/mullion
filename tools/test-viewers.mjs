// node tools/test-viewers.mjs [--shots <folder>] [--keep]
//
// Opens every viewer page in a headless Edge, with files made here: good ones, broken ones
// and hostile ones. Nothing is shown on the screen, and nothing leaves this machine.

import { spawn, spawnSync } from 'node:child_process';
import { createReadStream, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { dirname, extname, join, normalize, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argument = name => { const at = process.argv.indexOf(name); return at < 0 ? null : process.argv[at + 1]; };
const shots = argument('--shots');
const work = mkdtempSync(join(tmpdir(), 'mullion-viewers-'));
const files = join(work, 'files');
mkdirSync(files);
if (shots) {
    mkdirSync(shots, { recursive: true });
}

// ---------------------------------------------------------------- files

function knot(segments = 220, sides = 24) {
    const positions = [], normals = [], indices = [];
    const at = t => { const r = 1 + 0.42 * Math.cos(3 * t); return [r * Math.cos(2 * t), r * Math.sin(2 * t), 0.42 * Math.sin(3 * t)]; };
    const sub = (a, b) => a.map((v, i) => v - b[i]);
    const unit = a => { const l = Math.hypot(...a) || 1; return a.map(v => v / l); };
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    for (let i = 0; i <= segments; i++) {
        const t = i / segments * 2 * Math.PI, p = at(t);
        const along = unit(sub(at(t + 0.001), p));
        const out = unit(cross(along, unit([p[0], p[1], 0.3])));
        const up = cross(out, along);
        for (let j = 0; j <= sides; j++) {
            const a = j / sides * 2 * Math.PI;
            const n = out.map((v, k) => v * Math.cos(a) + up[k] * Math.sin(a));
            normals.push(...n);
            positions.push(...p.map((v, k) => v + 0.17 * n[k]));
        }
    }
    for (let i = 0; i < segments; i++) {
        for (let j = 0; j < sides; j++) {
            const a = i * (sides + 1) + j, b = a + sides + 1;
            indices.push(a, b, a + 1, b, b + 1, a + 1);
        }
    }
    return { positions, normals, indices };
}

function gltf({ positions, normals, indices }) {
    const times = [0, 2, 4];
    const parts = [new Float32Array(positions), new Float32Array(normals), new Uint32Array(indices), new Float32Array(times), new Float32Array([0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, -1])];
    let offset = 0;
    const views = parts.map(part => { const view = { buffer: 0, byteOffset: offset, byteLength: part.byteLength }; offset += part.byteLength; return view; });
    const buffer = Buffer.concat(parts.map(part => Buffer.from(part.buffer)));
    const range = [0, 1, 2].map(axis => positions.filter((_, i) => i % 3 === axis)).map(v => [Math.min(...v), Math.max(...v)]);
    return {
        buffer,
        json: {
            asset: { version: '2.0' }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ mesh: 0 }],
            meshes: [{ primitives: [{ attributes: { POSITION: 0, NORMAL: 1 }, indices: 2, material: 0 }] }],
            materials: [{ pbrMetallicRoughness: { baseColorFactor: [0.05, 0.32, 0.8, 1], metallicFactor: 0.35, roughnessFactor: 0.28 } }],
            accessors: [
                { bufferView: 0, componentType: 5126, count: positions.length / 3, type: 'VEC3', min: range.map(r => r[0]), max: range.map(r => r[1]) },
                { bufferView: 1, componentType: 5126, count: normals.length / 3, type: 'VEC3' },
                { bufferView: 2, componentType: 5125, count: indices.length, type: 'SCALAR' },
                { bufferView: 3, componentType: 5126, count: 3, type: 'SCALAR', min: [0], max: [4] },
                { bufferView: 4, componentType: 5126, count: 3, type: 'VEC4' },
            ],
            animations: [{ samplers: [{ input: 3, output: 4 }], channels: [{ sampler: 0, target: { node: 0, path: 'rotation' } }] }],
            bufferViews: views, buffers: [{ byteLength: buffer.length }],
        },
    };
}

function glb({ json, buffer }) {
    const pad = (data, by) => Buffer.concat([data, Buffer.alloc((4 - data.length % 4) % 4, by)]);
    const text = pad(Buffer.from(JSON.stringify(json)), 0x20), body = pad(buffer, 0);
    const head = (...words) => Buffer.from(new Uint32Array(words).buffer);
    return Buffer.concat([head(0x46546c67, 2, 28 + text.length + body.length), head(text.length, 0x4e4f534a), text, head(body.length, 0x004e4942), body]);
}

function stl({ positions, indices }) {
    const data = Buffer.alloc(84 + indices.length / 3 * 50);
    data.writeUInt32LE(indices.length / 3, 80);
    for (let i = 0; i < indices.length; i += 3) {
        for (let corner = 0; corner < 3; corner++) {
            for (let axis = 0; axis < 3; axis++) {
                data.writeFloatLE(positions[indices[i + corner] * 3 + axis], 84 + i / 3 * 50 + 12 + corner * 12 + axis * 4);
            }
        }
    }
    return data;
}

function obj({ positions, normals, indices }) {
    const rows = ['mtllib model.mtl'];
    for (let i = 0; i < positions.length; i += 3) {
        rows.push(`v ${positions.slice(i, i + 3).join(' ')}`, `vn ${normals.slice(i, i + 3).join(' ')}`);
    }
    rows.push('usemtl copper');
    for (let i = 0; i < indices.length; i += 3) {
        rows.push(`f ${indices.slice(i, i + 3).map(v => `${v + 1}//${v + 1}`).join(' ')}`);
    }
    return rows.join('\n');
}

// The objects by number, as they stand in the file.
function pdf(objects) {
    const last = Math.max(...Object.keys(objects).map(Number));
    const at = {};
    let text = '%PDF-1.7\n';
    for (const number in objects) {
        at[number] = text.length;
        text += `${number} 0 obj\n${objects[number]}\nendobj\n`;
    }
    const table = text.length;
    text += `xref\n0 ${last + 1}\n0000000000 65535 f \n`;
    for (let i = 1; i <= last; i++) {
        text += at[i] ? `${String(at[i]).padStart(10, '0')} 00000 n \n` : '0000000000 00001 f \n';
    }
    return `${text}trailer\n<</Size ${last + 1}/Root 1 0 R>>\nstartxref\n${table}\n%%EOF\n`;
}

const write = (name, data) => writeFileSync(join(files, name), data);
const mesh = knot();
const model = gltf(mesh);
write('model.glb', glb(model));
write('model.stl', stl(mesh));
write('model.obj', obj(mesh));
write('model.mtl', 'newmtl copper\nKd 0.72 0.35 0.18\nKs 0.4 0.4 0.4\nNs 60\n');
write('model.bin', model.buffer);
write('parts.gltf', JSON.stringify({ ...model.json, buffers: [{ byteLength: model.buffer.length, uri: 'model.bin' }] }));
write('reaches-out.gltf', JSON.stringify({ ...model.json, buffers: [{ byteLength: model.buffer.length, uri: 'https://example.com/model.bin' }] }));
write('reaches-up.gltf', JSON.stringify({ ...model.json, buffers: [{ byteLength: model.buffer.length, uri: '../secret.bin' }] }));
writeFileSync(join(work, 'secret.bin'), model.buffer);
write('empty.gltf', JSON.stringify({ asset: { version: '2.0' }, scene: 0, scenes: [{ nodes: [] }] }));
write('model.fbx', 'FBX');
write('wheel.svg', `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 240 240"><style>@keyframes t{to{transform:rotate(360deg)}}g{animation:t 6s linear infinite;transform-origin:120px 120px}</style><g fill="none" stroke="#0067c0" stroke-width="10"><circle cx="120" cy="120" r="90"/>${[0, 45, 90, 135].map(a => `<path d="M30 120H210" transform="rotate(${a} 120 120)"/>`).join('')}</g><circle cx="120" cy="120" r="16" fill="#c42b1c"><animate attributeName="r" values="16;26;16" dur="2s" repeatCount="indefinite"/></circle></svg>`);
write('textured.mtl', 'newmtl paint\nKd 1 1 1\nmap_Kd paint.png\n');
write('unpainted.mtl', 'newmtl paint\nKd 1 1 1\nmap_Kd gone.png\n');
for (const library of ['textured', 'unpainted']) {
    write(`${library}.obj`, `mtllib ${library}.mtl\nv -1 -1 0\nv 1 -1 0\nv 1 1 0\nv -1 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\nusemtl paint\nf 1/1/1 2/2/1 3/3/1 4/4/1\n`);
}
write('paint.png', Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAEklEQVR4nGPQ6z6g132AAUIBACcCBeU6rx6PAAAAAElFTkSuQmCC', 'base64'));
write('spaces.obj', `mtllib a${' '.repeat(300000)}b\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n`);
write('adapts.svg', '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><style>path{stroke:#000}@media (prefers-color-scheme: dark){path{stroke:#fff}}</style><path d="M8 24h32M24 8v32" stroke-width="6"/></svg>');
const pdfPage = parent => `<</Type/Page/Parent ${parent} 0 R/MediaBox[0 0 300 300]/Resources<<>>>>`;
const catalog = '<</Type/Catalog/Pages 2 0 R>>';
write('no-pages.pdf', pdf({ 1: catalog, 2: '<</Type/Pages/Count 0/Kids[]>>' }));
write('no-first-page.pdf', pdf({ 1: catalog, 2: '<</Type/Pages/Count 2/Kids[7 0 R 3 0 R]>>', 3: pdfPage(2) }));
write('a-billion-pages.pdf', pdf({ 1: catalog, 2: '<</Type/Pages/Count 1000000002/Kids[3 0 R 4 0 R 5 0 R]>>', 3: pdfPage(2), 4: '<</Type/Pages/Parent 2 0 R/Count 1000000000/Kids[6 0 R]>>', 5: pdfPage(2), 6: pdfPage(4) }));
write('white.svg', '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><path d="M8 24h32M24 8v32" stroke="#fff" stroke-width="6"/></svg>');
write('hostile.svg', '<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><script>top.document.title="taken"</script><image href="https://example.com/x.png" width="9" height="9"/><foreignObject width="50" height="50"><iframe xmlns="http://www.w3.org/1999/xhtml" src="https://example.com"/></foreignObject><rect width="100" height="100" fill="#0a0"/></svg>');
const noise = Buffer.from(Array.from({ length: 4096 }, (_, i) => (i * 7919 + 13) % 251));
for (const kind of ['pdf', 'glb', 'gltf', 'obj', 'stl', 'svg', 'mp4']) {
    write(`broken.${kind}`, noise);
    write(`nothing.${kind}`, '');
}
const ffmpeg = (...rest) => spawnSync('ffmpeg', ['-loglevel', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=640x360:rate=30:duration=8', '-f', 'lavfi', '-i', 'sine=frequency=330:duration=8', ...rest], { cwd: files });
const hasVideo = ffmpeg('-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-c:a', 'aac', 'clip.mp4').status === 0;
if (hasVideo) {
    ffmpeg('-c:v', 'libvpx-vp9', '-b:v', '1M', '-c:a', 'libopus', 'clip.webm');
    write('unplayed.mp4', readFileSync(join(files, 'clip.mp4')));
}

// ---------------------------------------------------------------- what the app does

const types = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm', '.svg': 'image/svg+xml', '.pdf': 'application/pdf', '.mp4': 'video/mp4', '.webm': 'video/webm', '.gif': 'image/gif' };
const asked = [];
const server = createServer((request, response) => {
    const path = decodeURIComponent(new URL(request.url, 'http://x').pathname);
    asked.push(path);
    const [base, rest] = path.startsWith('/viewers/file/') ? [files, path.slice(14)] : path.startsWith('/viewers/') ? [join(root, 'viewers'), path.slice(9)] : [null, null];
    const file = base && normalize(join(base, rest));
    if (!file?.startsWith(base) || !existsSync(file) || !statSync(file).isFile()) {
        response.writeHead(404).end();
        return;
    }
    // WebKit on Linux: a page can read what the app serves, and a video can't.
    if (rest.startsWith('unplayed') && request.headers['sec-fetch-dest'] === 'video') {
        response.writeHead(415).end();
        return;
    }
    const { size } = statSync(file);
    const head = { 'content-type': types[extname(file).toLowerCase()] ?? 'application/octet-stream', 'accept-ranges': 'bytes' };
    const range = /^bytes=(\d*)-(\d*)$/.exec(request.headers.range ?? '');
    if (range && size) {
        const from = range[1] ? Number(range[1]) : size - Number(range[2]);
        const to = range[1] && range[2] ? Math.min(Number(range[2]), size - 1) : size - 1;
        response.writeHead(206, { ...head, 'content-length': to - from + 1, 'content-range': `bytes ${from}-${to}/${size}` });
        createReadStream(file, { start: from, end: to }).pipe(response);
    } else {
        response.writeHead(200, { ...head, 'content-length': size });
        request.method === 'HEAD' ? response.end() : createReadStream(file).pipe(response);
    }
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const origin = `http://127.0.0.1:${server.address().port}`;

// ---------------------------------------------------------------- the browser

const edge = [process.env.MULLION_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe'].find(path => path && existsSync(path));
const browser = spawn(edge, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${join(work, 'profile')}`, '--no-first-run', '--mute-audio', '--enable-unsafe-swiftshader', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const endpoint = await new Promise((done, failed) => {
    let text = '';
    browser.stderr.on('data', data => {
        text += data;
        const found = /DevTools listening on (ws:\S+)/.exec(text);
        if (found) {
            done(found[1]);
        }
    });
    browser.on('exit', () => failed(new Error(text)));
});
const socket = new WebSocket(endpoint);
await new Promise(done => socket.addEventListener('open', done));
let last = 0;
const pending = new Map(), listeners = new Set();
socket.addEventListener('message', ({ data }) => {
    const message = JSON.parse(data);
    if (message.id) {
        const { done, failed } = pending.get(message.id);
        pending.delete(message.id);
        message.error ? failed(new Error(message.error.message)) : done(message.result);
    } else {
        listeners.forEach(listener => listener(message));
    }
});
const send = (method, params = {}, sessionId) => new Promise((done, failed) => {
    pending.set(++last, { done, failed });
    socket.send(JSON.stringify({ id: last, method, params, sessionId }));
});
const sleep = ms => new Promise(done => setTimeout(done, ms));

async function openPage(url, size = [900, 640], { webkit = true, userAgent } = {}) {
    const { browserContextId } = await send('Target.createBrowserContext');
    const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: size[0], height: size[1] });
    const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
    const call = (method, params) => send(method, params, sessionId);
    const problems = [], outside = [];
    listeners.add(({ sessionId: from, method, params }) => {
        if (from !== sessionId) {
            return;
        }
        if (method === 'Runtime.exceptionThrown') {
            problems.push(params.exceptionDetails.exception?.description ?? params.exceptionDetails.text);
        } else if (method === 'Log.entryAdded' && /Content Security Policy/.test(params.entry.text)) {
            problems.push(params.entry.text);
        } else if (method === 'Network.responseReceived' && !params.response.url.startsWith(origin) && !/^(data|blob):/.test(params.response.url)) {
            outside.push(params.response.url);
        }
    });
    await Promise.all(['Page', 'Runtime', 'Log', 'Network'].map(domain => call(`${domain}.enable`)));
    await call('Emulation.setDeviceMetricsOverride', { width: size[0], height: size[1], deviceScaleFactor: 1, mobile: false });
    if (userAgent) {
        await call('Emulation.setUserAgentOverride', { userAgent });
    }
    await call('Page.addScriptToEvaluateOnNewDocument', { source: `window.told=[];const host={postMessage:m=>told.push(m)};${webkit ? 'window.webkit={messageHandlers:{host}}' : 'chrome.webview={...host,addEventListener(){}}'}` });
    await call('Page.navigate', { url });
    const evaluate = async expression => {
        const { result, exceptionDetails } = await call('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true, userGesture: true });
        if (exceptionDetails) {
            throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
        }
        return result.value;
    };
    return {
        call, evaluate, problems, outside,
        async until(expression, ms = 15000) {
            for (const end = Date.now() + ms; Date.now() < end; await sleep(50)) {
                const value = await evaluate(expression).catch(() => null);
                if (value) {
                    return value;
                }
            }
            throw new Error(`waited in vain for ${expression}: ${await evaluate('JSON.stringify(window.told)')} ${problems.join(' | ')}`);
        },
        async key(key, { modifiers = 0, text } = {}) {
            const code = key.length === 1 ? key.toUpperCase().charCodeAt(0) : { Enter: 13, Escape: 27, F3: 114, ArrowLeft: 37, ArrowRight: 39, Tab: 9 }[key];
            await call('Input.dispatchKeyEvent', { type: text ? 'keyDown' : 'rawKeyDown', key, text, windowsVirtualKeyCode: code, modifiers });
            await call('Input.dispatchKeyEvent', { type: 'keyUp', key, windowsVirtualKeyCode: code, modifiers });
        },
        async shot(name) {
            if (shots) {
                const { data } = await call('Page.captureScreenshot', { format: 'png' });
                writeFileSync(join(shots, `${name}.png`), Buffer.from(data, 'base64'));
            }
        },
        close: () => send('Target.disposeBrowserContext', { browserContextId }),
    };
}

const address = (kind, file, theme = 'dark') => `${origin}/viewers/${kind}/index.html?src=${encodeURIComponent(`../file/${encodeURIComponent(file)}`)}&name=${encodeURIComponent(file)}&theme=${theme}`;
const ready = `told.find(m => m.type === 'ready')`;
const error = `told.find(m => m.type === 'error')?.text`;

// A PDF of 30 pages, with links out of it and inside it.
{
    const page = await openPage('about:blank');
    const pages = Array.from({ length: 30 }, (_, i) => `<h1 id="p${i + 1}">Chapter ${i + 1}</h1><p>The quick brown fox jumps over the lazy dog. ${i % 10 === 4 ? 'A needle in page ' + (i + 1) + '.' : ''}</p><p><a href="https://example.com/${i + 1}">Outside</a> and <a href="#p20">chapter 20</a>.</p>`).join('');
    await page.evaluate(`document.write(${JSON.stringify(`<title>Test</title><style>h1{break-before:page}h1:first-of-type{break-before:auto}body{font:16px Georgia}</style>${pages}`)})`);
    const { data } = await page.call('Page.printToPDF', { generateDocumentOutline: true, generateTaggedPDF: true });
    write('book.pdf', Buffer.from(data, 'base64'));
    await page.close();
}

// ---------------------------------------------------------------- the tests

let failures = 0;
async function test(name, run) {
    const started = Date.now();
    try {
        await run();
        console.log(`ok    ${name} (${Date.now() - started} ms)`);
    } catch (problem) {
        failures++;
        console.log(`FAIL  ${name}\n      ${problem.message}`);
    }
}
const equal = (actual, expected, what) => {
    if (JSON.stringify(actual) !== JSON.stringify(expected)) {
        throw new Error(`${what}: ${JSON.stringify(actual)}, not ${JSON.stringify(expected)}`);
    }
};
const clean = page => {
    equal(page.problems, [], 'problems in the page');
    equal(page.outside, [], 'answers from outside');
};
// More than one flat color. Read from a screenshot, because a canvas that stands still has
// given its picture away.
async function drawn(page) {
    const { data } = await page.call('Page.captureScreenshot', { format: 'png', clip: { x: 0, y: 60, width: 900, height: 560, scale: 0.2 } });
    return page.evaluate(`(async () => { const i = await createImageBitmap(new Blob([Uint8Array.from(atob('${data}'), c => c.charCodeAt(0))])); const x = new OffscreenCanvas(i.width, i.height).getContext('2d'); x.drawImage(i, 0, 0); return new Set(new Uint32Array(x.getImageData(0, 0, i.width, i.height).data.buffer)).size; })()`);
}

for (const theme of ['dark', 'light']) {
    await test(`PDF, ${theme}`, async () => {
        const page = await openPage(address('pdf', 'book.pdf', theme));
        await page.until(ready);
        equal(await page.evaluate(`document.querySelector('#pages').textContent`), 'of 30', 'pages');
        equal(await page.evaluate(`document.activeElement.id`), 'scroll', 'focus');
        await page.until(`document.querySelector('.textLayer')?.textContent.includes('quick brown fox')`);
        await page.shot(`pdf-${theme}`);

        await page.key('f', { modifiers: 2 });
        equal(await page.evaluate(`document.activeElement.placeholder`), 'Find in PDF', 'focus after Ctrl+F');
        await page.call('Input.insertText', { text: 'needle' });
        await page.until(`document.querySelector('#find .value').textContent === '1 of 3'`);
        await page.key('Enter');
        await page.until(`document.querySelector('#find .value').textContent === '2 of 3'`);
        await page.until(`document.querySelector('.highlight.selected')`);
        await page.shot(`pdf-find-${theme}`);
        await page.key('Escape');
        equal(await page.evaluate(`[document.querySelector('#find').hidden, document.activeElement.id]`), [true, 'scroll'], 'after Esc');

        await page.evaluate(`document.querySelector('#page').focus(), document.querySelector('#page').value = '1'`);
        await page.key('Enter');
        await page.until(`document.querySelector('.page[data-page-number="1"] a[href^="https"]')`);
        await page.evaluate(`document.querySelector('.page[data-page-number="1"] a[href^="https"]').click()`);
        equal(await page.evaluate(`told.filter(m => m.type === 'open')`), [{ type: 'open', url: 'https://example.com/1' }], 'opened');
        await page.evaluate(`document.querySelector('.page[data-page-number="1"] a[href^="#"]').click()`);
        await page.until(`document.querySelector('#page').value === '20'`);
        clean(page);
        await page.close();
    });
    for (const file of ['model.glb', 'parts.gltf', 'model.obj', 'model.stl']) {
        await test(`${file}, ${theme}`, async () => {
            const page = await openPage(address('3d', file, theme));
            await page.until(ready);
            await page.shot(`3d-${file.replace('.', '-')}-${theme}`);
            const colors = await drawn(page);
            if (colors < 25) {
                throw new Error(`${colors} colors: nothing was drawn`);
            }
            await page.key('ArrowLeft');
            clean(page);
            await page.close();
        });
    }
    await test(`SVG, ${theme}`, async () => {
        const page = await openPage(address('svg', 'wheel.svg', theme));
        await page.until(ready);
        equal(await page.evaluate(`document.querySelector('.content').dataset.ground`), 'light', 'ground');
        const before = (await page.call('Page.captureScreenshot', { format: 'png' })).data;
        await sleep(400);
        if (before === (await page.call('Page.captureScreenshot', { format: 'png' })).data) {
            throw new Error('the animation stands still');
        }
        await page.shot(`svg-${theme}`);
        await page.evaluate(`fromApp({ type: 'theme', value: 'light' })`);
        equal(await page.evaluate(`document.documentElement.dataset.theme`), 'light', 'theme');
        clean(page);
        await page.close();
    });
    for (const file of hasVideo ? ['clip.mp4', 'clip.webm'] : []) {
        await test(`${file}, ${theme}`, async () => {
            const page = await openPage(address('video', file, theme));
            await page.until(ready);
            equal(await page.evaluate(`document.querySelector('video').paused`), true, 'paused');
            await page.evaluate(`document.querySelector('video').currentTime = 6`);
            await page.until(`!document.querySelector('video').seeking && document.querySelector('video').currentTime >= 5.9`);
            await page.shot(`video-${file.replace('.', '-')}-${theme}`);
            await page.evaluate(`document.querySelector('video').play()`);
            await page.until(`document.querySelector('video').currentTime > 6.3`);
            clean(page);
            await page.close();
        });
    }
}
await test('White drawing gets a dark ground', async () => {
    const page = await openPage(address('svg', 'white.svg', 'light'));
    await page.until(ready);
    equal(await page.evaluate(`document.querySelector('.content').dataset.ground`), 'dark', 'ground');
    await page.close();
});
await test('Drawing with colors for each theme keeps a ground to be seen on', async () => {
    const page = await openPage(address('svg', 'adapts.svg', 'light'));
    await page.until(ready);
    equal(await page.evaluate(`document.querySelector('.content').dataset.ground`), 'light', 'ground');
    await page.evaluate(`fromApp({ type: 'theme', value: 'dark' })`);
    await page.until(`document.querySelector('.content').dataset.ground === 'dark'`);
    await page.close();
});
for (const file of ['textured.obj', 'unpainted.obj', 'spaces.obj']) {
    await test(`${file} isn’t black`, async () => {
        const page = await openPage(address('3d', file));
        await page.until(ready);
        await sleep(700);
        const { data } = await page.call('Page.captureScreenshot', { format: 'png', clip: { x: 440, y: 310, width: 20, height: 20, scale: 1 } });
        const light = await page.evaluate(`(async () => { const i = await createImageBitmap(new Blob([Uint8Array.from(atob('${data}'), c => c.charCodeAt(0))])); const x = new OffscreenCanvas(20, 20).getContext('2d'); x.drawImage(i, 0, 0); return Math.max(...x.getImageData(10, 10, 1, 1).data.slice(0, 3)); })()`);
        if (light < 60) {
            throw new Error(`${light} of 255`);
        }
        await page.close();
    });
}
await test('Model moves with Shift and an arrow key', async () => {
    const page = await openPage(address('3d', 'model.glb'));
    await page.until(ready);
    const shot = async () => (await page.call('Page.captureScreenshot', { format: 'png', clip: { x: 0, y: 60, width: 200, height: 560, scale: 0.5 } })).data;
    const empty = await shot();
    for (let i = 0; i < 12; i++) {
        await page.key('ArrowRight', { modifiers: 8 });
    }
    await sleep(600);
    if (await shot() === empty) {
        throw new Error('it is where it was');
    }
    await page.close();
});
await test('Slow pinch makes a PDF larger', async () => {
    const page = await openPage(address('pdf', 'book.pdf'));
    await page.until(ready);
    const percent = () => page.evaluate(`parseInt(document.querySelectorAll('.bar button')[2].textContent)`);
    const before = await percent();
    for (let i = 0; i < 100; i++) {
        await page.call('Input.dispatchMouseEvent', { type: 'mouseWheel', x: 400, y: 300, deltaX: 0, deltaY: -1, modifiers: 2 });
    }
    await sleep(300);
    const by = await percent() / before;
    if (Math.abs(by - 1.65) > 0.05) {
        throw new Error(`${by.toFixed(2)} times, not 1.65`);
    }
    await page.close();
});
if (hasVideo) {
    const paused = `document.querySelector('video').paused`;
    for (const webkit of [true, false]) {
        await test(`Space plays and pauses a video, ${webkit ? 'where the web view has no such key' : 'where the web view does it itself'}`, async () => {
            const page = await openPage(address('video', 'clip.mp4'), undefined, { webkit });
            await page.until(ready);
            equal(await page.evaluate(`document.activeElement.localName`), 'video', 'focus');
            for (const expected of [false, true]) {
                await page.key(' ', { text: ' ' });
                await sleep(300);
                equal(await page.evaluate(paused), expected, 'paused');
            }
            clean(page);
            await page.close();
        });
    }
    const userAgent = 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15';
    await test('A video is read whole where the app can’t serve one', async () => {
        const page = await openPage(address('video', 'unplayed.mp4'), undefined, { userAgent });
        await page.until(ready);
        equal(await page.evaluate(`document.querySelector('video').src.split(':')[0]`), 'blob', 'address');
        await page.key(' ', { text: ' ' });
        await page.until(`document.querySelector('video').currentTime > 0.3`);
        clean(page);
        await page.close();
    });
    for (const [file, said] of [['broken.mp4', 'damaged'], ['gone.mp4', 'anymore']]) {
        await test(`${file} says what is wrong there too`, async () => {
            const page = await openPage(address('video', file), undefined, { userAgent });
            const text = await page.until(error);
            if (!text.includes(said)) {
                throw new Error(text);
            }
            await page.close();
        });
    }
}
await test('Hostile SVG does nothing', async () => {
    const page = await openPage(address('svg', 'hostile.svg'));
    await page.until(ready);
    await sleep(300);
    equal(await page.evaluate(`document.title`), 'hostile.svg', 'title');
    equal(page.outside, [], 'answers from outside');
    await page.close();
});
for (const [file, kind] of [['broken.pdf', 'pdf'], ['nothing.pdf', 'pdf'], ['broken.glb', '3d'], ['nothing.glb', '3d'], ['broken.gltf', '3d'], ['nothing.gltf', '3d'], ['broken.obj', '3d'], ['nothing.obj', '3d'], ['broken.stl', '3d'], ['nothing.stl', '3d'], ['empty.gltf', '3d'], ['reaches-out.gltf', '3d'], ['reaches-up.gltf', '3d'], ['model.fbx', '3d'], ['broken.svg', 'svg'], ['nothing.svg', 'svg'], ['broken.mp4', 'video'], ['nothing.mp4', 'video'], ['no-pages.pdf', 'pdf'], ['no-first-page.pdf', 'pdf'], ['a-billion-pages.pdf', 'pdf'], ['gone.pdf', 'pdf'], ['gone.glb', '3d'], ['gone.svg', 'svg'], ['gone.mp4', 'video']]) {
    await test(`${file} says what is wrong`, async () => {
        const page = await openPage(address(kind, file));
        const text = await page.until(error);
        if (file.startsWith('gone') !== text.includes('anymore')) {
            throw new Error(text);
        }
        equal(await page.evaluate(`document.querySelector('.message').textContent`), text, 'on the page');
        equal(await page.evaluate(`!!${ready}`), false, 'ready');
        equal(page.outside, [], 'answers from outside');
        console.log(`      ${text}`);
        if (file === 'broken.pdf') {
            await page.shot('error');
        }
        await page.close();
    });
}
await test('Only a file beside the page is opened', async () => {
    for (const src of ['https://example.com/a.pdf', '//example.com/a.pdf', 'file:///C:/a.pdf', '']) {
        const page = await openPage(`${origin}/viewers/pdf/index.html?src=${encodeURIComponent(src)}&name=x`);
        await page.until(error);
        equal(page.outside, [], src);
        await page.close();
    }
});
equal(asked.filter(path => path.includes('secret')), [], 'reached for');

socket.close();
browser.kill();
server.close();
await sleep(500);
if (!process.argv.includes('--keep')) {
    rmSync(work, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
} else {
    console.log(work);
}
console.log(failures ? `${failures} failed` : 'All passed');
process.exit(failures ? 1 : 0);
