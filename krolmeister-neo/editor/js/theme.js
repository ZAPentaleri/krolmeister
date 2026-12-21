// Part of the Krolmeister Project (2019-2026).
// The editor's side of the NEO design language (docs/spec/neo-design.md): the icon set shared with the in-game
// interface (01_preface.lua, R.ui.ICONS), drawn as SVG; the tokens' colors for drawing on canvases; and the scheme
// switch (System, Light, Dark), remembered in this browser.
(function (root) {
    "use strict";
    const T = {};

    // The in-game interface's tokens by scheme, the same as the runtime's R.theme_schemes and R.theme_sizes
    // (01_preface.lua; tests/check.js compares them): what a game's look starts from.
    T.SCHEMES = {
        dark: {
            ground: "#16171b", surface: "#202228", raised: "#2a2d35", line: "#3c404b", text: "#e8e7e3", muted: "#a3a6ae",
            accent: "#7ba6e8", accent_text: "#0e1420", selected: "#2e3c52", mark: "#f2c94c",
            danger: "#f07f73", warning: "#e8b04e", success: "#7cc68c", note: "#92b2d4",
            control: "#30343f", control_hover: "#3f4656", control_line: "#545b6b", control_text: "#e8e7e3",
            disabled: "#2a2c32", disabled_text: "#7d8089",
            veil: "#0c0d10cc", veil_text: "#f2f1ec", scrim: "#00000099",
            page: "#f4eedc", page_text: "#1c1e26", page_muted: "#6b655a", page_line: "#80583a", page_tab: "#e2d8bf",
            scene_text: "#f2f1ec", scene_title: "#f2c94c", graybox: "#ff50c8",
        },
        light: {
            ground: "#f4f3ef", surface: "#ffffff", raised: "#ecebe6", line: "#d6d3cb", text: "#22242a", muted: "#5f626a",
            accent: "#3a6bb0", accent_text: "#ffffff", selected: "#dbe6f6", mark: "#94670a",
            danger: "#b3362b", warning: "#8f5a00", success: "#2c7a3c", note: "#4f6a86",
            control: "#ffffff", control_hover: "#eef3fb", control_line: "#c9c5bb", control_text: "#22242a",
            disabled: "#ecebe6", disabled_text: "#808289",
            veil: "#ffffffe0", veil_text: "#22242a", scrim: "#14141873",
            page: "#fffdf6", page_text: "#1c1e26", page_muted: "#6b655a", page_line: "#80583a", page_tab: "#ece4cc",
            scene_text: "#f2f1ec", scene_title: "#f2c94c", graybox: "#ff50c8",
        },
    };
    T.SIZES = {
        radius_control: 4, radius_panel: 6, line_thin: 1, line_thick: 2, focus_width: 2,
        text_small: 13, text_body: 16, text_reply: 15, text_title: 20, text_display: 26,
        font: "arial", font_bold: "arial-bold",
    };

    // Strokes on a 16 by 16 grid: ["line", x1, y1, x2, y2, ...] a path, ["fill", x1, y1, ...] a filled shape,
    // ["dot", x, y, r]. The same numbers as the runtime's R.ui.ICONS (tests/check.js compares them).
    T.ICONS = {
        add: [["line", 8, 3, 8, 13], ["line", 3, 8, 13, 8]],
        remove: [["line", 4, 4, 12, 12], ["line", 12, 4, 4, 12]],
        close: [["line", 4, 4, 12, 12], ["line", 12, 4, 4, 12]],
        minus: [["line", 3, 8, 13, 8]],
        up: [["fill", 8, 4, 13, 11, 3, 11]],
        down: [["fill", 3, 5, 13, 5, 8, 12]],
        left: [["fill", 11, 3, 11, 13, 4, 8]],
        right: [["fill", 5, 3, 12, 8, 5, 13]],
        play: [["fill", 5, 3, 13, 8, 5, 13]],
        check: [["line", 3, 8, 7, 12, 13, 4]],
        dot: [["dot", 8, 8, 4]],
        menu: [["line", 3, 4, 13, 4], ["line", 3, 8, 13, 8], ["line", 3, 12, 13, 12]],
    };
    // The words each icon stands for, read aloud and shown as the button's tip.
    T.ICON_NAMES = { add: "Add", remove: "Remove", close: "Close", minus: "Less", up: "Up", down: "Down", left: "Previous",
        right: "Next", play: "Play", check: "Done", dot: "New", menu: "Menu" };
    // Glyphs written as a button's whole label, and the icon drawn in their place.
    T.GLYPHS = { "✕": "remove", "+": "add", "−": "minus", "↑": "up", "↓": "down", "←": "left", "→": "right", "▶": "play" };

    const NS = "http://www.w3.org/2000/svg";
    T.icon = function (name) {
        const svg = document.createElementNS(NS, "svg");
        svg.setAttribute("viewBox", "0 0 16 16");
        svg.setAttribute("class", "ico");
        svg.setAttribute("aria-hidden", "true");
        for (const s of T.ICONS[name] || []) {
            let el;
            if (s[0] === "dot") {
                el = document.createElementNS(NS, "circle");
                el.setAttribute("cx", s[1]); el.setAttribute("cy", s[2]); el.setAttribute("r", s[3]);
                el.setAttribute("fill", "currentColor");
            } else {
                const pts = s.slice(1);
                const d = pts.reduce((acc, v, i) => acc + (i % 2 === 0 ? (i === 0 ? "M" : " L") + v : "," + v), "") + (s[0] === "fill" ? " Z" : "");
                el = document.createElementNS(NS, "path");
                el.setAttribute("d", d);
                if (s[0] === "fill") el.setAttribute("fill", "currentColor");
                else { el.setAttribute("fill", "none"); el.setAttribute("stroke", "currentColor"); el.setAttribute("stroke-width", "1.75"); el.setAttribute("stroke-linecap", "round"); el.setAttribute("stroke-linejoin", "round"); }
            }
            svg.append(el);
        }
        return svg;
    };

    // A button whose whole label is one of the glyphs: the icon in its place, its name as the tip and for readers.
    T.iconize = function (button) {
        const name = T.GLYPHS[button.textContent];
        if (!name) return button;
        button.textContent = "";
        button.append(T.icon(name));
        button.classList.add("icon");
        if (!button.title) button.title = T.ICON_NAMES[name];
        if (!button.getAttribute("aria-label")) button.setAttribute("aria-label", button.title);
        return button;
    };

    // A token's color as the page has it now ("--mark", "--cv-guide"...), for drawing on a canvas.
    let cache = {};
    T.color = function (token, fallback) {
        if (cache[token]) return cache[token];
        if (typeof getComputedStyle !== "function") return fallback || "#888";
        const v = getComputedStyle(document.documentElement).getPropertyValue(token).trim();
        return (cache[token] = v || fallback || "#888");
    };
    if (typeof matchMedia === "function") matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => { cache = {}; });

    // The scheme: "system", "light" or "dark".
    const KEY = "neo-editor-scheme";
    T.scheme = function () { try { return localStorage.getItem(KEY) || "system"; } catch (e) { return "system"; } };
    T.setScheme = function (s) {
        cache = {};
        if (s === "light" || s === "dark") document.documentElement.dataset.theme = s;
        else delete document.documentElement.dataset.theme;
        try { localStorage.setItem(KEY, s); } catch (e) { /* the choice lasts this visit only */ }
        if (root.NeoApp && root.NeoApp.project && root.NeoApp.current) root.NeoApp.open(root.NeoApp.current);
    };
    T.schemeSwitch = function () {
        const label = document.createElement("label");
        label.className = "scheme";
        label.title = "The editor's colors";
        const sel = document.createElement("select");
        sel.setAttribute("aria-label", "Colors");
        for (const [v, l] of [["system", "System"], ["light", "Light"], ["dark", "Dark"]]) {
            const o = document.createElement("option");
            o.value = v; o.textContent = l;
            sel.append(o);
        }
        sel.value = T.scheme();
        sel.addEventListener("change", () => T.setScheme(sel.value));
        label.append(sel);
        return label;
    };
    if (typeof document !== "undefined") {
        const s = T.scheme();
        if (s === "light" || s === "dark") document.documentElement.dataset.theme = s;
        const bar = document.querySelector("header.bar");
        const nav = bar && bar.querySelector("nav");
        if (nav) nav.append(T.schemeSwitch());
    }

    root.NeoTheme = T;
    if (typeof module !== "undefined") module.exports = T;
})(typeof self !== "undefined" ? self : globalThis);
