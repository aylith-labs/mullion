// An SVG as a picture: animations run, and nothing else in it does. As an <img> it has
// no scripts, loads nothing and can't be told from any other picture by the page.

import { name, source } from '../host.js';
import { failToOpen, iconButton, onZoom, shown } from '../shared.js';

const bar = document.querySelector('.bar');
const content = document.querySelector('.content');
const image = document.querySelector('img');
const padding = 24;

let width = 0, height = 0; // as the file says
let scale = 1, left = 0, top = 0;
let fitted = true;

const value = document.createElement('button');
value.type = 'button';
value.dataset.tip = 'Fit to the pane';
value.addEventListener('click', fit);
let chosen = false;
const ground = iconButton('contrast', 'Switch background', () => {
    chosen = true;
    content.dataset.ground = content.dataset.ground === 'dark' ? 'light' : 'dark';
});
bar.append(iconButton('minus', 'Zoom out', () => zoom(1 / 1.2)), value, iconButton('plus', 'Zoom in', () => zoom(1.2)), ground);

function draw() {
    const room = content.getBoundingClientRect();
    const w = width * scale, h = height * scale;
    // What fits is in the middle. What doesn't can't be lost past an edge.
    left = w <= room.width ? (room.width - w) / 2 : Math.min(padding, Math.max(room.width - w - padding, left));
    top = h <= room.height ? (room.height - h) / 2 : Math.min(padding, Math.max(room.height - h - padding, top));
    image.style.width = `${w}px`;
    image.style.height = `${h}px`;
    image.style.transform = `translate(${left}px, ${top}px)`;
    content.classList.toggle('moves', w > room.width || h > room.height);
    value.textContent = `${Math.round(scale * 100)}%`;
}

function fitScale() {
    const room = content.getBoundingClientRect();
    return Math.max(0.01, Math.min((room.width - 2 * padding) / width, (room.height - 2 * padding) / height));
}

function fit() {
    fitted = true;
    scale = fitScale();
    draw();
}

function zoom(by, at) {
    const room = content.getBoundingClientRect();
    const x = (at ? at.clientX : room.left + room.width / 2) - room.left;
    const y = (at ? at.clientY : room.top + room.height / 2) - room.top;
    const least = Math.min(fitScale(), 0.1);
    const most = Math.max(fitScale() * 20, 20);
    const next = Math.max(least, Math.min(most, scale * by));
    left = x - (x - left) * next / scale;
    top = y - (y - top) * next / scale;
    scale = next;
    fitted = false;
    draw();
}

// White on nothing was drawn for a dark page.
function groundFor() {
    try {
        const canvas = new OffscreenCanvas(48, 48);
        const context = canvas.getContext('2d', { willReadFrequently: true });
        context.drawImage(image, 0, 0, 48, 48);
        const { data } = context.getImageData(0, 0, 48, 48);
        let seen = 0, light = 0;
        for (let i = 0; i < data.length; i += 4) {
            const alpha = data[i + 3] / 255;
            seen += alpha;
            light += alpha * (0.2126 * data[i] + 0.7152 * data[i + 1] + 0.0722 * data[i + 2]) / 255;
        }
        return seen && light / seen > 0.8 && seen < 0.9 * 48 * 48 ? 'dark' : 'light';
    } catch {
        return 'light';
    }
}

// A drawing may have colors for each theme. It has the new ones two frames later.
addEventListener('themechange', () => requestAnimationFrame(() => requestAnimationFrame(() => {
    if (width && !chosen) {
        content.dataset.ground = groundFor();
    }
})));

onZoom(content, { by: zoom, reset: fit });
content.addEventListener('dblclick', fit);
content.addEventListener('pointerdown', event => {
    if (event.button === 0 && content.classList.contains('moves')) {
        content.setPointerCapture(event.pointerId);
        content.classList.add('moving');
    }
});
content.addEventListener('pointermove', event => {
    if (content.classList.contains('moving')) {
        left += event.movementX;
        top += event.movementY;
        fitted = false;
        draw();
    }
});
for (const type of ['pointerup', 'pointercancel']) {
    content.addEventListener(type, () => content.classList.remove('moving'));
}
content.addEventListener('wheel', event => {
    if (!event.ctrlKey && content.classList.contains('moves')) {
        event.preventDefault();
        left -= event.shiftKey ? event.deltaY : event.deltaX;
        top -= event.shiftKey ? 0 : event.deltaY;
        draw();
    }
}, { passive: false });
content.addEventListener('keydown', event => {
    const by = { ArrowLeft: [60, 0], ArrowRight: [-60, 0], ArrowUp: [0, 60], ArrowDown: [0, -60] }[event.key];
    if (by && !event.ctrlKey && !event.altKey && !event.metaKey) {
        event.preventDefault();
        left += by[0];
        top += by[1];
        draw();
    }
});
new ResizeObserver(() => {
    if (width) {
        fitted ? fit() : draw();
    }
}).observe(content);

image.addEventListener('load', () => {
    // A drawing may have no size of its own.
    width = image.naturalWidth || 300;
    height = image.naturalHeight || 150;
    content.setAttribute('aria-label', name);
    content.dataset.ground = groundFor();
    fit();
    shown();
    content.focus({ preventScroll: true });
});
image.addEventListener('error', () => failToOpen(source, 'This SVG didn’t open. The file is damaged, or it isn’t an SVG.'));
if (source) {
    image.src = source.href;
} else {
    failToOpen(source);
}
