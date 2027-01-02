// The one place where a viewer page talks to the app that shows it. The app is a
// WebView2 on Windows and a WKWebView on the Mac, and a page never has to know which.
//
// To the app:    { type: "ready" }  { type: "title", text }  { type: "open", url }  { type: "error", text }
// From the app:  { type: "theme", value: "dark" | "light" }
//
// WebView2 posts a message. WKWebView has nothing like that, so there the app runs
// `fromApp({ type: "theme", value: "dark" })` in the page.

const app = window.chrome?.webview ?? window.webkit?.messageHandlers?.host;
const parameters = new URLSearchParams(location.search);

// Left out, the page is called what it shows: "PDF", "Video".
export const name = parameters.get('name') || document.title;

// The file, or null when what was asked for isn't beside this page: a viewer shows what
// the app gives it, and never an address.
export const source = (() => {
    const src = parameters.get('src') ?? '';
    if (!src || /^[a-z][a-z0-9+.-]*:/i.test(src) || /^[\\/]{2}/.test(src)) {
        return null;
    }
    const url = new URL(src, location.href);
    return url.protocol === location.protocol && url.host === location.host ? url : null;
})();

export function post(message) {
    app?.postMessage(message);
}

// Something the person clicked, for the app to open somewhere else.
export function open(url) {
    if (/^(https?|mailto):/i.test(url)) {
        post({ type: 'open', url });
    }
}

function setTheme(value) {
    document.documentElement.dataset.theme = value === 'light' ? 'light' : 'dark';
    dispatchEvent(new Event('themechange'));
}

globalThis.fromApp = message => {
    if (message?.type === 'theme') {
        setTheme(message.value);
    }
};
window.chrome?.webview?.addEventListener('message', event => globalThis.fromApp(event.data));

setTheme(parameters.get('theme') ?? (matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark'));
if (parameters.has('name')) {
    document.title = name;
    post({ type: 'title', text: name });
}
