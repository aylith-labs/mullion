// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What runs in a page of a program written for orzma before the page's own scripts:
// window.orzma, and the keys that the program wants for itself. See inc/OrzmaProtocol.h.

#pragma once

#include <OrzmaProtocol.h>

namespace Microsoft::Terminal::Orzma
{
    // The keys go first, and to nobody else in the page. It can change what every object here
    // does, so the script takes what it needs before the page has a chance to. Only this script
    // knows `secret`, and so the page can't press keys in the terminal by itself.
    inline constexpr std::wstring_view PageScriptText{ LR"js(((secret, bridge, keys) => {
    const host = window.chrome && window.chrome.webview;
    if (!host) return;
    const post = host.postMessage.bind(host);
    const call = Reflect.apply;
    const reader = name => { const get = Object.getOwnPropertyDescriptor(KeyboardEvent.prototype, name).get; return event => call(get, event, []); };
    const read = { key: reader('key'), code: reader('keyCode'), alt: reader('altKey'), ctrl: reader('ctrlKey'), shift: reader('shiftKey'), meta: reader('metaKey') };
    const state = KeyboardEvent.prototype.getModifierState;
    addEventListener('keydown', event => {
        if (!event.isTrusted) return;
        const typed = call(state, event, ['AltGraph']);
        const key = read.key(event), code = read.code(event);
        const held = (read.alt(event) && !typed ? 1 : 0) | (read.ctrl(event) && !typed ? 2 : 0) | (read.shift(event) ? 4 : 0) | (read.meta(event) ? 8 : 0);
        for (let i = 0; i < keys.length; i++) {
            const wanted = keys[i];
            if (wanted[1] ? wanted[1] === key && (wanted[2] | 4) === (held | 4) : wanted[0] === code && wanted[2] === held) {
                event.preventDefault();
                event.stopImmediatePropagation();
                post(secret + code + ' ' + held + ' ' + (typed ? 1 : 0) + ' ' + key);
                return;
            }
        }
    }, true);

    const handlers = {};
    handlers['orzma.keys'] = message => { keys = message.keys; };
    host.addEventListener('message', event => {
        const message = event.data;
        const handler = message && handlers[message.kind];
        if (handler) handler(message);
    });
    post({ kind: 'orzma.ready' });
    if (!bridge) return;
    // A frame in the page can tell the program something, and hears nothing from it.
    const whole = window === window.top;

    let count = 0;
    const calls = new Map();
    const listeners = new Map();
    const pack = value => {
        if (!(value instanceof Uint8Array)) return value;
        let text = '';
        for (let i = 0; i < value.length; i += 8192) text += String.fromCharCode.apply(null, value.subarray(i, i + 8192));
        return { __u8: btoa(text) };
    };
    const unpack = value => value && typeof value === 'object' && typeof value.__u8 === 'string' ? Uint8Array.from(atob(value.__u8), ch => ch.charCodeAt(0)) : value;
    handlers['orzma'] = message => {
        const waiting = calls.get(message.reqId);
        if (!waiting) return;
        calls.delete(message.reqId);
        if (message.ok) waiting.resolve(unpack(message.value));
        else waiting.reject(new Error(message.error));
    };
    handlers['orzma.event'] = message => {
        const payload = unpack(message.payload);
        for (const handler of [...(listeners.get(message.event) || [])]) {
            try { handler(payload); } catch (error) { console.error(error); }
        }
    };
    const api = {
        call(method, params) {
            if (typeof method !== 'string') return Promise.reject(new TypeError('orzma.call: method must be a string'));
            if (!whole) return Promise.reject(new Error('orzma.call: not from a frame in the page'));
            const reqId = 'o' + count++;
            return new Promise((resolve, reject) => {
                calls.set(reqId, { resolve, reject });
                try {
                    post({ kind: 'orzma.call', reqId, method, params: pack(params) });
                } catch (error) {
                    calls.delete(reqId);
                    reject(error);
                }
            });
        },
        on(event, handler) { listeners.set(event, [...(listeners.get(event) || []), handler]); },
        off(event, handler) { listeners.set(event, (listeners.get(event) || []).filter(other => other !== handler)); },
        emit(event, payload) { post({ kind: 'orzma.emit', event, payload: pack(payload) }); },
    };
    Object.defineProperty(window, 'orzma', { value: Object.freeze(api) });

    // A page that scrolls in a way of its own has a handler too, and then this one leaves it alone.
    api.on('scroll', payload => {
        if (listeners.get('scroll').length > 1) return;
        const page = innerHeight;
        const by = { down: 60, up: -60, halfDown: page / 2, halfUp: -page / 2, pageDown: page, pageUp: -page }[payload && payload.action];
        if (by) scrollBy({ top: by, behavior: 'instant' });
        else if (payload && payload.action === 'top') scrollTo({ top: 0, behavior: 'instant' });
        else if (payload && payload.action === 'bottom') scrollTo({ top: document.documentElement.scrollHeight, behavior: 'instant' });
    });
}))js" };

    inline std::wstring PageScript(const Registration& registration, const std::wstring_view secret)
    {
        const auto keys = registration.keys.load();
        return std::wstring{ PageScriptText } + L"('" + std::wstring{ secret } + L"', " + (registration.bridge ? L"true" : L"false") + L", " +
               til::u8u16(details::line(details::list(keys ? *keys : Chords{}))) + L");";
    }

    // What the script above sends for a key, or nothing when it wasn't the script.
    inline std::optional<PressedKey> ReadPressedKey(std::wstring_view message, const std::wstring_view secret)
    {
        if (secret.empty() || !message.starts_with(secret))
        {
            return std::nullopt;
        }
        message.remove_prefix(secret.size());
        std::array<int, 3> numbers{};
        for (auto& number : numbers)
        {
            const auto space = message.find(L' ');
            if (space == 0 || space > 3)
            {
                return std::nullopt;
            }
            for (const auto ch : message.substr(0, space))
            {
                if (ch < L'0' || ch > L'9')
                {
                    return std::nullopt;
                }
                number = number * 10 + (ch - L'0');
            }
            message.remove_prefix(space + 1);
        }
        if (numbers[0] < 1 || numbers[0] > 254 || numbers[1] > 15 || message.empty() || message.size() > 32)
        {
            return std::nullopt;
        }
        return PressedKey{ numbers[0], numbers[1], numbers[2] != 0, std::wstring{ message } };
    }
}
