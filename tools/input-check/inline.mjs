// node inline.mjs <folder> <address>: shows a page between lines of text, and writes down every
// key that comes here. It starts when there is a file named "go", and what is in one named "do" it
// prints.
import { randomBytes } from 'node:crypto';
import { appendFileSync, existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { hostname } from 'node:os';

const [folder, url] = process.argv.slice(2);
const say = (verb, keys, data) => process.stdout.write(`\x1b]6473;0;${verb};${keys}${data ? `:${Buffer.from(data).toString('base64')}` : ''}\x1b\\`);
writeFileSync(`${folder}/typed`, '');
process.stdin.setRawMode(true);
process.stdin.on('data', (data) => appendFileSync(`${folder}/typed`, data));

const id = randomBytes(16).toString('hex');
writeFileSync(`${folder}/id`, id);
console.log('Before the page');
while (!existsSync(`${folder}/go`)) {
    await new Promise((done) => setTimeout(done, 10));
}
say('r', `i=${id};n=0;s=meta`, JSON.stringify({ type: 'url', text: 'A page', host: hostname().toLowerCase(), url }));
process.stdout.write(`${'\r\n'.repeat(18)}\x1b[18A`);
say('p', `i=${id};r=18;c=80`);
process.stdout.write('\x1b[18B\rAfter the page\r\n');

setInterval(() => {
    if (existsSync(`${folder}/do`)) {
        const text = readFileSync(`${folder}/do`, 'utf8');
        rmSync(`${folder}/do`);
        process.stdout.write(text);
    }
}, 50);
