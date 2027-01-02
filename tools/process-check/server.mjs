// The web pages that the test beside this file opens cards for. Usage: node server.mjs <port> <folder>
import http from 'node:http';
import { appendFileSync, readFileSync, writeFileSync } from 'node:fs';

const [port, folder] = process.argv.slice(2);
const page = (title, extra = '', picture = 'good.png') =>
    `<!doctype html><html><head><title>${title}</title><link rel="icon" href="/good.png"><meta property="og:image" content="/${picture}">${extra}</head><body><h1>${title}</h1></body></html>`;
const pages = {
    '/good': page('A page like any other'),
    '/again': page('The page after that'),
    '/crash': page('A page that crashes', '<!-- mullion-reader:crash -->'),
    '/hang': page('A page that hangs', '<!-- mullion-reader:hang -->'),
    '/picture': page('A page with a bad picture', '', 'crash.png?page'),
};
// What was asked for, for the test to read.
writeFileSync(`${folder}/requests.txt`, '');
http.createServer((request, response) => {
    appendFileSync(`${folder}/requests.txt`, `${request.url}\n`);
    const [path] = request.url.split('?');
    if (pages[request.url]) {
        response.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
        response.end(pages[request.url]);
    } else if (/^\/\w+\.png$/.test(path)) {
        response.writeHead(200, { 'content-type': 'image/png' });
        response.end(readFileSync(folder + path));
    } else {
        response.writeHead(404);
        response.end();
    }
}).listen(Number(port), '127.0.0.1');
