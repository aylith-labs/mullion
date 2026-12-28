import { readFileSync, mkdirSync, writeFileSync } from 'node:fs';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

// Documentation only: this does not build, install or restart Mullion.
const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const original = readFileSync(resolve(root, 'docs/index.html'), 'latin1');
if (!original.includes('<head>') || /<base\b/i.test(original)) throw new Error('Unexpected homepage structure');
const newline = original.includes('\r\n') ? '\r\n' : '\n';
// Relative assets, feature navigation and dynamically generated links resolve
// to the same docs directory on both the custom domain and repository prefix.
const home = original.replace('<head>', '<head>' + newline + '<base href="../">')
	.replaceAll('href="#main"', 'href="home/#main"');
mkdirSync(resolve(root, 'docs/home'), { recursive: true });
writeFileSync(resolve(root, 'docs/home/index.html'), home, 'latin1');
console.log('Generated full original feature-tour /home; terminal binaries untouched');

// Compare says "In the next release" on the rows whose feature the download
// does not have yet: features.js knows which (RELEASE and after).
const window = {};
new Function('window', readFileSync(resolve(root, 'docs/features.js'), 'utf8'))(window);
const newer = new Set(window.FEATURES.filter((f) => f.after === window.RELEASE).map((f) => f.id));
const comparePath = resolve(root, 'docs/compare/windows-terminal.html');
const compare = readFileSync(comparePath, 'latin1');
const marked = compare
	.replace(/<small class="nx">.*<\/small>\r?\n/g, '')
	.replace(/(<article data-id="([^"]+)"[^>]*>\r?\n<h3>.*<\/h3>(\r?\n))/g, (all, row, id, eol) => (newer.has(id) ? row + '<small class="nx">In the next release</small>' + eol : row));
if (marked !== compare) writeFileSync(comparePath, marked, 'latin1');
console.log(`Compare: ${marked.split('class="nx"').length - 1} rows in the next release`);
