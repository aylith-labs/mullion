import { source } from '../host.js';
import { fail, failToOpen, shown } from '../shared.js';

const video = document.querySelector('video');

const isWebKit = Boolean(window.webkit?.messageHandlers);

// WebKit on Linux plays nothing that an app serves itself, but it does play what the page
// has in memory. So a video is read whole there, if it isn't too large for that.
const readsWhole = isWebKit && /Linux/.test(navigator.userAgent);
const mostToRead = 500 * 1024 * 1024;
let readAlready = false;

async function playFromMemory() {
    readAlready = true;
    const answer = await fetch(source);
    const size = Number(answer.headers.get('content-length'));
    if (!answer.ok || size > mostToRead) {
        await answer.body?.cancel();
        throw new Error(answer.ok ? 'too large' : 'not read');
    }
    video.src = `${URL.createObjectURL(await answer.blob())}#t=0.001`;
}

function doesNotPlay() {
    failToOpen(source, 'This video doesn’t play here. The file is damaged, or its format isn’t supported.');
}

video.addEventListener('loadeddata', () => {
    shown();
    if (!video.videoWidth) {
        const note = document.createElement('p');
        note.className = 'note';
        note.textContent = 'Only the sound plays. The picture is in a format that isn’t supported here.';
        document.body.append(note);
    }
    video.focus();
});

video.addEventListener('error', () => {
    if (video.error?.code === MediaError.MEDIA_ERR_NETWORK) {
        fail('The video stopped loading. The file was moved, or it can’t be read right now.');
    } else if (readsWhole && !readAlready && source) {
        playFromMemory().catch(doesNotPlay);
    } else {
        doesNotPlay();
    }
});

// The space bar belongs to the video, wherever the focus is. Chromium has that key for a video
// itself, and for the buttons on it, which look like the video from here. WebKit has not.
addEventListener('keydown', event => {
    if (event.key === ' ' && (isWebKit || event.target !== video) && !event.ctrlKey && !event.altKey && !event.metaKey) {
        event.preventDefault();
        event.stopPropagation();
        if (!event.repeat) {
            video.paused ? video.play() : video.pause();
        }
    }
}, { capture: true });

if (source) {
    // Without a moment to show, WebKit shows nothing before somebody presses play.
    video.src = `${source.href}#t=0.001`;
} else {
    failToOpen(source);
}
