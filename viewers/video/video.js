import { source } from '../host.js';
import { fail, failToOpen, shown } from '../shared.js';

const video = document.querySelector('video');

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
    } else {
        failToOpen(source, 'This video doesn’t play here. The file is damaged, or its format isn’t supported.');
    }
});

// The space bar belongs to the video, wherever the focus is.
addEventListener('keydown', event => {
    if (event.key === ' ' && event.target !== video && !event.ctrlKey && !event.altKey && !event.metaKey) {
        event.preventDefault();
        video.paused ? video.play() : video.pause();
    }
});

if (source) {
    // Without a moment to show, WebKit shows nothing before somebody presses play.
    video.src = `${source.href}#t=0.001`;
} else {
    failToOpen(source);
}
