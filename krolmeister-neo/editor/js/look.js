// Part of the Krolmeister Project (2019-2026).
// The game's look: the theme of NEO's default in-game interface (docs/spec/neo-design.md; the manifest's "theme",
// docs/spec/neo-package-format.md). Its data and what it compiles to; the page that edits it is js/look-page.js.
//
// In neo-project.json: game.theme = { scheme: "dark" | "light", colors: { role: "#rrggbb" | "#rrggbbaa" },
//                                     sizes: { token: number }, font: "", font_bold: "" }
// Only what differs from the scheme is kept; an empty theme writes nothing to the manifest.
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const T = root.NeoTheme || (typeof require !== "undefined" ? require("./theme.js") : null);

    const L = {};
    L.HEX = /^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$/;
    L.newTheme = () => ({ scheme: "dark", colors: {}, sizes: {}, font: "", font_bold: "" });
    L.normalize = function (t) {
        t = Object.assign(L.newTheme(), t || {});
        if (t.scheme !== "light") t.scheme = "dark";
        t.colors = Object.assign({}, t.colors || {});
        t.sizes = Object.assign({}, t.sizes || {});
        for (const k of Object.keys(t.colors)) if (!t.colors[k]) delete t.colors[k];
        for (const k of Object.keys(t.sizes)) if (t.sizes[k] === "" || t.sizes[k] == null) delete t.sizes[k];
        return t;
    };
    // The theme in use: the scheme's tokens with the game's changes over them.
    L.resolve = function (t) {
        t = L.normalize(t);
        const out = Object.assign({ scheme: t.scheme }, T.SCHEMES[t.scheme], T.SIZES);
        for (const [k, v] of Object.entries(t.colors)) if (k in T.SCHEMES.dark) out[k] = v;
        for (const [k, v] of Object.entries(t.sizes)) if (k in T.SIZES && typeof T.SIZES[k] === "number" && Number(v) > 0) out[k] = Number(v);
        if (t.font) out.font = t.font;
        if (t.font_bold) out.font_bold = t.font_bold;
        return out;
    };
    // The manifest's "theme", or null when the game keeps the default look.
    L.manifestTheme = function (t) {
        t = L.normalize(t);
        const m = {};
        if (t.scheme === "light") m.scheme = "light";
        for (const [k, v] of Object.entries(t.colors)) if (k in T.SCHEMES.dark && L.HEX.test(v)) m[k] = v.toLowerCase();
        for (const [k, v] of Object.entries(t.sizes)) if (k in T.SIZES && Number(v) > 0) m[k] = Number(v);
        if (t.font) m.font = t.font;
        if (t.font_bold) m.font_bold = t.font_bold;
        return Object.keys(m).length ? m : null;
    };

    const X = {
        normalize(out) { out.game.theme = L.normalize(out.game.theme); },
        compileManifest(p, m) { const t = L.manifestTheme(p.game.theme); if (t) m.theme = t; },
        validate(p, files, add) {
            const t = p.game.theme || {};
            for (const [k, v] of Object.entries(t.colors || {})) {
                if (!(k in T.SCHEMES.dark)) add("warning", "The look names a color the interface does not have: " + k, { kind: "look" });
                else if (v && !L.HEX.test(v)) add("error", "The look's color " + k + " is not #rrggbb or #rrggbbaa: " + v, { kind: "look" });
            }
            for (const [k, v] of Object.entries(t.sizes || {})) {
                if (!(k in T.SIZES)) add("warning", "The look names a size the interface does not have: " + k, { kind: "look" });
                else if (v !== "" && !(Number(v) > 0)) add("error", "The look's size " + k + " is not a number above 0: " + v, { kind: "look" });
            }
        },
    };
    F.extend(X);
    root.NeoLook = L;
    if (typeof module !== "undefined") module.exports = L;
})(typeof self !== "undefined" ? self : globalThis);
