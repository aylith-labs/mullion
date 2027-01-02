// PDF with text that can be selected and searched, and links that work. Everything that
// reads the file is pdf.js, in a worker of its own.

import { open, source } from '../host.js';
import { fail, failToOpen, hasCommandKey, iconButton, onZoom, shown } from '../shared.js';
import * as pdfjs from './pdfjs/build/pdf.min.mjs';
import { EventBus, FindState, PDFFindController, PDFLinkService, PDFViewer } from './pdfjs/web/pdf_viewer.mjs';

const here = path => new URL(`pdfjs/${path}`, import.meta.url).href;
pdfjs.GlobalWorkerOptions.workerSrc = here('build/pdf.worker.min.mjs');

const bar = document.querySelector('.bar');
const scroll = document.querySelector('#scroll');
const page = document.querySelector('#page');
const pages = document.querySelector('#pages');
const find = document.querySelector('#find');
const findText = find.querySelector('input');
const found = find.querySelector('.value');

const eventBus = new EventBus();
const linkService = new PDFLinkService({ eventBus });
const findController = new PDFFindController({ eventBus, linkService });
const viewer = new PDFViewer({
    container: scroll,
    eventBus,
    linkService,
    findController,
    annotationMode: pdfjs.AnnotationMode.ENABLE,
    imageResourcesPath: here('web/images/'),
});
linkService.setViewer(viewer);

// --- zoom

const value = document.createElement('button');
value.type = 'button';
value.dataset.tip = 'Fit to the width';
value.addEventListener('click', () => { viewer.currentScaleValue = 'page-width'; });
bar.append(
    iconButton('find', 'Find in PDF', openFind),
    iconButton('minus', 'Zoom out', () => zoom(1 / 1.2)),
    value,
    iconButton('plus', 'Zoom in', () => zoom(1.2)),
);

// pdf.js keeps to whole percents. What is left over counts the next time, or a slow pinch
// would do nothing.
let rest = 1;

function zoom(by, at) {
    if (viewer.pdfDocument) {
        rest *= by;
        const now = viewer.currentScale;
        const next = Math.round(now * rest * 100) / 100;
        if (next === now) {
            return;
        }
        by = next / now;
        rest = next < 0.1 || next > 10 ? 1 : rest / by;
        viewer.updateScale({ scaleFactor: by, drawingDelay: 200, origin: at ? [at.clientX, at.clientY] : undefined });
    }
}

onZoom(scroll, { by: zoom, reset: () => { viewer.currentScaleValue = 'auto'; } });
eventBus.on('scalechanging', ({ scale }) => { value.textContent = `${Math.round(scale * 100)}%`; });
eventBus.on('pagesinit', () => { viewer.currentScaleValue = 'auto'; });
new ResizeObserver(() => {
    const fitted = viewer.currentScaleValue;
    if (viewer.pdfDocument && (fitted === 'auto' || fitted === 'page-width')) {
        viewer.currentScaleValue = fitted;
    }
    viewer.update();
}).observe(scroll);

// --- pages

eventBus.on('pagechanging', ({ pageNumber }) => {
    if (document.activeElement !== page) {
        page.value = pageNumber;
    }
});
eventBus.on('pagerendered', shown);
page.addEventListener('focus', () => page.select());
page.addEventListener('blur', () => { page.value = viewer.currentPageNumber; });
page.addEventListener('keydown', event => {
    if (event.key === 'Enter') {
        const wanted = Number.parseInt(page.value, 10);
        if (wanted >= 1) {
            viewer.currentPageNumber = Math.min(wanted, viewer.pagesCount);
        }
        scroll.focus();
    } else if (event.key === 'Escape') {
        scroll.focus();
    }
});

// --- links

scroll.addEventListener('click', event => {
    const link = event.target.closest?.('a[href]');
    // Links inside the document are the link service's.
    if (link && !link.getAttribute('href').startsWith('#')) {
        event.preventDefault();
        open(link.href);
    }
});

// --- finding

find.append(
    iconButton('up', 'Previous match', () => search('again', true)),
    iconButton('down', 'Next match', () => search('again', false)),
    iconButton('close', 'Close', closeFind),
);

function search(type, findPrevious = false) {
    eventBus.dispatch('find', { source: find, type, query: findText.value, caseSensitive: false, entireWord: false, highlightAll: true, findPrevious, matchDiacritics: false });
}

function openFind() {
    if (!viewer.pdfDocument) {
        return;
    }
    find.hidden = false;
    const selected = getSelection().toString().trim();
    if (selected && selected.length < 100 && !selected.includes('\n')) {
        findText.value = selected;
    }
    findText.focus();
    findText.select();
    search('');
}

function closeFind() {
    find.hidden = true;
    eventBus.dispatch('findbarclose', { source: find });
    scroll.focus();
}

function count({ current = 0, total = 0 } = {}, state) {
    found.textContent = !findText.value ? '' : total ? `${current} of ${total}` : state === FindState.NOT_FOUND ? 'No matches' : '';
}

eventBus.on('updatefindmatchescount', ({ matchesCount }) => count(matchesCount));
eventBus.on('updatefindcontrolstate', ({ state, matchesCount }) => count(matchesCount, state));
findText.addEventListener('input', () => search(''));
find.addEventListener('keydown', event => {
    if (event.key === 'Enter' && event.target === findText && !event.isComposing) {
        search('again', event.shiftKey);
    } else if (event.key === 'Escape') {
        closeFind();
    }
});
addEventListener('keydown', event => {
    const key = event.key.toLowerCase();
    if (hasCommandKey(event) && key === 'f') {
        event.preventDefault();
        openFind();
    } else if ((event.key === 'F3' || (hasCommandKey(event) && key === 'g')) && !find.hidden) {
        event.preventDefault();
        search('again', event.shiftKey);
    }
});

// --- opening

const ask = document.querySelector('#password');
const secret = document.querySelector('#secret');

function asking(on) {
    ask.hidden = !on;
    bar.inert = scroll.parentElement.inert = on;
}

function askPassword(answer, reason) {
    asking(true);
    if (reason === pdfjs.PasswordResponses.INCORRECT_PASSWORD) {
        ask.querySelector('label').textContent = 'That isn’t the password. Try again.';
    }
    secret.value = '';
    secret.focus();
    ask.onsubmit = event => {
        event.preventDefault();
        asking(false);
        answer(secret.value);
    };
}

// A file can claim any number of pages, and each of them takes room before it is drawn.
const mostPages = 50000;
const tooLarge = new Error('too many pages');

async function load() {
    const task = pdfjs.getDocument({
        url: source.href,
        cMapUrl: here('cmaps/'),
        cMapPacked: true,
        iccUrl: here('iccs/'),
        standardFontDataUrl: here('standard_fonts/'),
        wasmUrl: here('wasm/'),
        enableXfa: false,
        isEvalSupported: false,
    });
    task.onPassword = askPassword;
    const pdf = await task.promise;
    if (pdf.numPages > mostPages) {
        throw tooLarge;
    }
    // The viewer says nothing when it can't read the first page.
    await pdf.getPage(1);
    viewer.setDocument(pdf);
    linkService.setDocument(pdf);
    page.value = 1;
    page.style.width = `${Math.max(2, String(pdf.numPages).length) + 3}ch`;
    pages.textContent = `of ${pdf.numPages}`;
    scroll.focus();
}

if (source) {
    load().catch(error => {
        console.warn(error);
        asking(false);
        if (error === tooLarge || (error?.name === 'UnknownErrorException' && /worker/i.test(error.message))) {
            fail('This PDF is too large or too complex to show here.');
        } else {
            failToOpen(source, 'This PDF didn’t open. The file is damaged, or it isn’t a PDF.');
        }
    });
} else {
    failToOpen(source);
}
