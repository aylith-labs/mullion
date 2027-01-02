// What the viewers have in common around their content.

import { post } from './host.js';

let over = false;

addEventListener('keydown', event => {
    if (event.key === 'Tab') {
        document.body.classList.add('tabbing');
    }
}, true);
addEventListener('pointerdown', () => document.body.classList.remove('tabbing'), true);

// The file is on the screen.
export function shown() {
    if (!over) {
        over = true;
        document.body.classList.add('shown');
        post({ type: 'ready' });
    }
}

// There is nothing to show. One plain sentence, or two: what, and why.
export function fail(text) {
    document.body.classList.add('failed');
    let message = document.querySelector('.message');
    if (!message) {
        message = document.createElement('p');
        message.className = 'message';
        message.setAttribute('role', 'alert');
        document.body.append(message);
    }
    message.textContent = text;
    post({ type: 'error', text });
}

// Gone is not the same as broken, and the person can do something about it.
export async function failToOpen(source, what) {
    let status = 404;
    if (source) {
        try {
            status = (await fetch(source, { method: 'HEAD' })).status;
        } catch {
            // Nobody answers.
        }
    }
    fail(status === 404 ? 'The file isn’t there anymore. It was moved, renamed or deleted.' :
        status === 403 ? 'The file can’t be read. Another program may have it open, or it is on another computer.' : what);
}

const icons = {
    plus: 'M8 3v10M3 8h10',
    minus: 'M3 8h10',
    find: 'M7 11.5a4.5 4.5 0 1 0 0-9 4.5 4.5 0 0 0 0 9ZM10.5 10.5 14 14',
    up: 'M3.5 10 8 5.5l4.5 4.5',
    down: 'M3.5 6 8 10.5 12.5 6',
    close: 'm4 4 8 8M12 4l-8 8',
    reset: 'M2.5 6V2.5H6M10 2.5h3.5V6M13.5 10v3.5H10M6 13.5H2.5V10',
    play: 'M5 3.5v9l7.5-4.5Z',
    pause: 'M5.5 3.5v9M10.5 3.5v9',
    contrast: 'M8 14A6 6 0 1 0 8 2a6 6 0 0 0 0 12ZM8 2v12M8 5h4.9M8 8h6M8 11h4.9',
};

// A button that is only an icon, with its name as a tooltip and for a screen reader.
export function iconButton(icon, label, click) {
    const button = document.createElement('button');
    button.type = 'button';
    button.addEventListener('click', click);
    setButton(button, icon, label);
    return button;
}

export function setButton(button, icon, label) {
    button.innerHTML = `<svg viewBox="0 0 16 16" aria-hidden="true"><path d="${icons[icon]}"/></svg>`;
    button.setAttribute('aria-label', label);
    button.dataset.tip = label;
}

// Ctrl, or Command on a Mac.
export function hasCommandKey(event) {
    return (event.ctrlKey || event.metaKey) && !event.altKey;
}

// Ctrl with plus, minus and zero, and Ctrl with the wheel, which is also what a pinch on
// a touchpad arrives as, except in WebKit, which has events for it. The app would make the whole page larger instead.
export function onZoom(element, { by, reset }) {
    addEventListener('keydown', event => {
        if (!hasCommandKey(event)) {
            return;
        }
        if (event.key === '+' || event.key === '=') {
            by(1.2);
        } else if (event.key === '-') {
            by(1 / 1.2);
        } else if (event.key === '0') {
            reset();
        } else {
            return;
        }
        event.preventDefault();
    });
    element.addEventListener('wheel', event => {
        if (event.ctrlKey) {
            event.preventDefault();
            by(Math.exp(-Math.max(-60, Math.min(60, event.deltaY)) / 200), event);
        }
    }, { passive: false });
    let pinched = 1;
    element.addEventListener('gesturestart', event => {
        event.preventDefault();
        pinched = 1;
    });
    element.addEventListener('gesturechange', event => {
        event.preventDefault();
        by(event.scale / pinched, event);
        pinched = event.scale;
    });
}
