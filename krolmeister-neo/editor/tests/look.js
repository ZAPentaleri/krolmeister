// Part of the Krolmeister Project (2019-2026).
// The design language's check under Node: the editor's icons and in-game tokens (js/theme.js) are the runtime's
// (01_preface.lua), a game's look compiles to the manifest's "theme" and is checked, and the editor's style sheet
// uses only the tokens' names for its colors.
//     node tests/look.js
"use strict";
const fs = require("fs");
const path = require("path");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");
const T = globalThis.NeoTheme = require("../js/theme.js");
const L = require("../js/look.js");

let failed = 0;
function ok(cond, what) { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; }
const lua = fs.readFileSync(path.join(__dirname, "..", "..", "..", "krolmeister-engine", "core", "src", "neo", "runtime", "01_preface.lua"), "utf8");

// (A Lua table constructor of plain values read as JSON: { a = 1, b = { "x", 2 } }.)
function luaTable(src, start) {
    let i = src.indexOf("{", start), depth = 0, j = i;
    for (; j < src.length; j++) { if (src[j] === "{") depth++; else if (src[j] === "}" && --depth === 0) break; }
    const body = src.slice(i, j + 1)
        .replace(/--[^\n]*/g, "")
        .replace(/([A-Za-z_][A-Za-z0-9_]*)\s*=/g, '"$1":')
        .replace(/,(\s*[}\]])/g, "$1");
    // (Tables of keys stay objects; lists of values become arrays.)
    const json = body.replace(/\{(\s*(?:"[^"]*"|-?[\d.]+)(?:\s*,\s*(?:"[^"]*"|-?[\d.]+))*\s*)\}/g, "[$1]")
        .replace(/\{(\s*\[[\s\S]*?\]\s*(?:,\s*\[[\s\S]*?\]\s*)*)\}/g, "[$1]");
    return JSON.parse(json);
}

const schemes = luaTable(lua, lua.indexOf("R.theme_schemes = "));
ok(JSON.stringify(schemes.dark) === JSON.stringify(T.SCHEMES.dark), "the dark scheme's colors are the runtime's");
ok(JSON.stringify(schemes.light) === JSON.stringify(T.SCHEMES.light), "the light scheme's colors are the runtime's");
const sizes = luaTable(lua, lua.indexOf("R.theme_sizes = "));
ok(JSON.stringify(sizes) === JSON.stringify(T.SIZES), "the sizes and typefaces are the runtime's");
const icons = luaTable(lua, lua.indexOf("R.ui.ICONS = "));
ok(JSON.stringify(icons) === JSON.stringify(T.ICONS), "the icons are the runtime's (" + Object.keys(T.ICONS).length + ")");
ok(Object.keys(T.ICONS).every((k) => T.ICON_NAMES[k]), "every icon has a name");
ok(Object.values(T.GLYPHS).every((k) => T.ICONS[k]), "every glyph stands for an icon");

// (A look in the project: compiled, checked, left out when empty.)
const p = F.normalize(F.newProject("Look"));
ok(F.compileManifest(p).theme === undefined, "a game with the default look writes no theme");
p.game.theme.scheme = "light";
p.game.theme.colors.accent = "#AA3300";
p.game.theme.colors.veil = "#00000080";
p.game.theme.sizes.radius_panel = 10;
p.game.theme.font = "title";
const m = F.compileManifest(p);
ok(m.theme && m.theme.scheme === "light" && m.theme.accent === "#aa3300" && m.theme.veil === "#00000080" && m.theme.radius_panel === 10 && m.theme.font === "title",
    "a game's look compiles to the manifest's theme");
const r = L.resolve(p.game.theme);
ok(r.accent === "#AA3300" && r.surface === T.SCHEMES.light.surface && r.radius_control === 4, "the look in use is the scheme with the game's changes");
p.game.theme.colors.surface = "blue";
p.game.theme.colors.sparkle = "#ffffff";
p.game.theme.sizes.text_body = -3;
const probs = F.validate ? F.validate(p, {}) : F.check(p, {});
const about = probs.filter((x) => x.where && x.where.kind === "look");
ok(about.some((x) => x.level === "error" && /surface/.test(x.text)), "a color not written as #rrggbb is an error");
ok(about.some((x) => x.level === "warning" && /sparkle/.test(x.text)), "a color the interface does not have is a warning");
ok(about.some((x) => x.level === "error" && /text_body/.test(x.text)), "a size below 1 is an error");

// (The graybox: the project's setting carried to the manifest.)
const boxed = F.normalize({ game: { graybox: true } });
ok(F.compileManifest(boxed).graybox === true, "the manifest says graybox");

// (The style sheet colors everything through the tokens: no color written outside the token blocks.)
const css = fs.readFileSync(path.join(__dirname, "..", "editor.css"), "utf8");
const pages = css.slice(css.indexOf("/* ── the editor's pages ── */"));
const stray = (pages.match(/#[0-9a-fA-F]{3,8}\b(?![^{]*\{)/g) || []).filter((c) => c !== "#8884");
ok(stray.length === 0, "the editor's pages use the tokens' colors" + (stray.length ? ": " + stray.join(" ") : ""));
for (const gone of ["--bg)", "--panel)", "--panel2)", "--sel)", "--error)"]) ok(!css.includes("var(" + gone), "no style uses the retired name " + gone.slice(0, -1));

console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
