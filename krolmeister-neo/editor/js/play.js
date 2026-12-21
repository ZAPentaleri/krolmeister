// Part of the Krolmeister Project (2019-2026).
// Play in the editor: the package handed to Krolmeister's browser client (NEO or MONO flavor) in a window of its own.
//
// The hand-over, by window messages (any origin; the page and the player may both be opened from disk):
//   1. The editor opens the player page (its address is a setting) in a window named "krol-neo-play".
//   2. The player, once it can open a game, tells its opener:   { type: "krol-player-ready", protocol: 1 }
//   3. The editor answers with the package:   { type: "krol-play-package", protocol: 1, name: "id.krolpkg", bytes: ArrayBuffer }
//      and sends the same message again on each later Play while that window is open.
//   4. The player opens the bytes as it opens a package chosen by hand, closing any game it has open first.
// Where no ready message comes within a few seconds, the package is downloaded instead, to open by hand.
(function (root) {
    "use strict";
    const KEY = "neoEditor.playerUrl";
    // (The player the page names in <meta name="krol-player">, as the web site's copy of the editor does, taken from
    // the page's own address; else the browser client served on this computer by krolmeister-emu/platforms/web/serve.py.)
    const DEFAULT = (() => {
        try {
            const named = root.document && root.document.querySelector('meta[name="krol-player"]');
            if (named && named.content) return new URL(named.content, root.location.href).href;
        } catch (e) { /* the address below */ }
        return "http://127.0.0.1:8765/";
    })();
    let win = null, ready = false, pending = null, timer = null;

    function playerUrl() {
        try { return localStorage.getItem(KEY) || DEFAULT; } catch (e) { return DEFAULT; }
    }
    function setPlayerUrl(v) {
        try { if (v) localStorage.setItem(KEY, v); else localStorage.removeItem(KEY); } catch (e) { /* kept for this visit only */ }
    }

    function send() {
        if (!win || win.closed || !pending) return false;
        const copy = pending.bytes.slice().buffer;
        win.postMessage({ type: "krol-play-package", protocol: 1, name: pending.name, bytes: copy }, "*", [copy]);
        return true;
    }

    root.addEventListener("message", (e) => {
        const m = e.data;
        if (!m || m.type !== "krol-player-ready" || (win && e.source !== win)) return;
        ready = true;
        clearTimeout(timer);
        send();
    });

    // bytes: the package (Uint8Array); name: its file name; fallback(): called when the player does not answer.
    function play(bytes, name, fallback) {
        pending = { bytes, name };
        if (win && !win.closed && ready) { send(); win.focus(); return; }
        ready = false;
        win = root.open(playerUrl(), "krol-neo-play");
        if (!win) { fallback("the browser kept the player's window from opening"); return; }
        clearTimeout(timer);
        timer = setTimeout(() => { if (!ready) fallback("the player page did not answer (is its address right, and does it take packages from the editor?)"); }, 8000);
    }

    // (The player's window, for the authoring link's messages: js/authoring-panel.js.)
    const windowNow = () => (win && !win.closed ? win : null);

    root.NeoPlay = { play, playerUrl, setPlayerUrl, DEFAULT, windowNow };
})(typeof self !== "undefined" ? self : globalThis);
