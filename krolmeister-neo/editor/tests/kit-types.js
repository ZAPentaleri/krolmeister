// Part of the Krolmeister Project (2019-2026).
// Checks the Puzzle types page (js/kit-browser.js) against the engine, and with --write keeps what it learns for the
// page: each type's part ids (js/kit-types.js) and a preview picture (types/NAME.png).
//     node tests/kit-types.js KROLNEO FONTS OUT_FOLDER [--runtime DIR] [--write] [--only a,b,...]
// Run tests/kit-schema.js --write first, so that js/kit-schema.js lists every preset of the runtime.
// For every type that Use this type can make: a game holding the puzzle Use makes, compiled and checked; krolneo opens
// it, and it must be open (not solved at once) with parts of its own beside Leave. Its parts are listed and a picture
// of it taken.
"use strict";
const fs = require("fs");
const path = require("path");
const zlib = require("zlib");
const { execFile } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
globalThis.NeoKitDocs = require("../js/kit-docs.js");
const F = globalThis.NeoFormat = require("../js/format.js");
const KB = require("../js/kit-browser.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const runtime = rest.includes("--runtime") ? path.resolve(rest[rest.indexOf("--runtime") + 1]) : null;
const write = rest.includes("--write");
const only = rest.includes("--only") ? rest[rest.indexOf("--only") + 1].split(",") : null;
if (!krolneo || !fonts || !outArg) { console.error("node tests/kit-types.js KROLNEO FONTS OUT_FOLDER [--runtime DIR] [--write] [--only a,b]"); process.exit(2); }
const out = path.resolve(outArg);
fs.mkdirSync(path.join(out, "shots"), { recursive: true });
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };

// ── pictures ──────────────────────────────────────────────────────────────────
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (buf) => { let c = -1; for (const b of buf) c = CRC[(c ^ b) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
// A PNG of 8-bit RGB or RGBA as { w, h, rgb }.
function readPng(bytes) {
    let at = 8, w = 0, h = 0, type = 0;
    const idat = [];
    while (at < bytes.length) {
        const len = bytes.readUInt32BE(at), name = bytes.toString("latin1", at + 4, at + 8), data = bytes.subarray(at + 8, at + 8 + len);
        if (name === "IHDR") { w = data.readUInt32BE(0); h = data.readUInt32BE(4); type = data[9]; if (data[8] !== 8 || (type !== 2 && type !== 6)) throw new Error("not an 8-bit RGB picture"); }
        if (name === "IDAT") idat.push(data);
        at += 12 + len;
    }
    const raw = zlib.inflateSync(Buffer.concat(idat));
    const bpp = type === 6 ? 4 : 3, stride = w * bpp;
    const px = Buffer.alloc(h * stride);
    for (let y = 0; y < h; y++) {
        const f = raw[y * (stride + 1)], src = y * (stride + 1) + 1, dst = y * stride;
        for (let x = 0; x < stride; x++) {
            const a = x >= bpp ? px[dst + x - bpp] : 0, b = y ? px[dst - stride + x] : 0, c = x >= bpp && y ? px[dst - stride + x - bpp] : 0;
            let v = raw[src + x];
            if (f === 1) v += a; else if (f === 2) v += b; else if (f === 3) v += (a + b) >> 1;
            else if (f === 4) { const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
            px[dst + x] = v & 255;
        }
    }
    const rgb = Buffer.alloc(w * h * 3);
    for (let i = 0; i < w * h; i++) for (let k = 0; k < 3; k++) rgb[i * 3 + k] = px[i * bpp + k];
    return { w, h, rgb };
}
// The picture made smaller by a whole factor, each pixel the mean of its block.
function shrink(pic, by) {
    const w = Math.floor(pic.w / by), h = Math.floor(pic.h / by), rgb = Buffer.alloc(w * h * 3);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) for (let k = 0; k < 3; k++) {
        let s = 0;
        for (let j = 0; j < by; j++) for (let i = 0; i < by; i++) s += pic.rgb[((y * by + j) * pic.w + x * by + i) * 3 + k];
        rgb[(y * w + x) * 3 + k] = Math.round(s / (by * by));
    }
    return { w, h, rgb };
}
function writePng(pic) {
    const chunk = (name, data) => { const head = Buffer.alloc(8); head.writeUInt32BE(data.length, 0); head.write(name, 4, "latin1"); const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), data])), 0); return Buffer.concat([head, data, crc]); };
    const ihdr = Buffer.alloc(13);
    ihdr.writeUInt32BE(pic.w, 0); ihdr.writeUInt32BE(pic.h, 4); ihdr[8] = 8; ihdr[9] = 2;
    const raw = Buffer.alloc(pic.h * (pic.w * 3 + 1));
    for (let y = 0; y < pic.h; y++) pic.rgb.copy(raw, y * (pic.w * 3 + 1) + 1, y * pic.w * 3, (y + 1) * pic.w * 3);
    return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr), chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}

// Part ids as patterns: numbers become N, and more than three names after one head become ID.
function patterns(ids) {
    const groups = new Map();
    for (const id of ids) {
        const pat = id.split(":").map((s) => (/^\d+$/.test(s) ? "N" : s)).join(":");
        const head = pat.split(":")[0], n = pat.split(":").length;
        const key = n > 1 ? head + "/" + n : pat;
        if (!groups.has(key)) groups.set(key, new Set());
        groups.get(key).add(pat);
    }
    const out = [];
    for (const [key, set] of groups) {
        const list = [...set].sort();
        if (list.length > 3) out.push(key.split("/")[0] + ":" + Array(Number(key.split("/")[1]) - 1).fill("ID").join(":"));
        else out.push(...list);
    }
    return out.sort();
}

// ── each type ─────────────────────────────────────────────────────────────────
function run(args) {
    return new Promise((resolve) => execFile(krolneo, args, { encoding: "utf8", timeout: 120000, maxBuffer: 1 << 24 }, (e, stdout, stderr) => resolve({ code: e ? e.code || 1 : 0, text: String(stdout || "") + String(stderr || "") })));
}
async function check(name) {
    const p = F.newProject("Types");
    p.scripts = [];
    const z = KB.newPuzzle(p, name);
    if (!z) return { name, skipped: true };
    p.puzzles.push(z);
    p.scenes[0].places.push(Object.assign(F.newPlace("open", [10, 10, 40, 40]), { label: "open", click: [{ kind: "puzzle", puzzle: z.id }] }));
    const errors = F.validate(p, {}).filter((x) => x.level === "error").map((x) => x.text);
    const lua = F.compileLua(p);
    const slips = NeoLua.check(lua);
    const game = path.join(out, "games", name);
    for (const [file, data] of F.packageMembers(p, {})) { fs.mkdirSync(path.dirname(path.join(game, file)), { recursive: true }); fs.writeFileSync(path.join(game, file), data); }
    const script = path.join(out, "games", name + ".txt");
    fs.writeFileSync(script, "wait 300\nclick place:open\nwait 200\nskip\nstate\ntest kit parts\nshot " + name + ".png\n");
    const r = await run([game, "--script", script, "--fonts", fonts, "--shots", path.join(out, "shots")].concat(runtime ? ["--runtime", runtime] : []));
    const text = r.text.replace(/\r/g, "");
    fs.writeFileSync(path.join(out, "games", name + ".log"), text);
    const opened = new RegExp("puzzle=" + z.id + " ").test(text) && !/puzzle solved/.test(text);
    const after = text.split("> test kit parts\n")[1] || "";
    const ids = [];
    for (const line of after.split("\n")) { const m = line.match(/^(\S+) \[/); if (m) ids.push(m[1]); else if (ids.length || /^> /.test(line)) break; }
    const own = ids.filter((id) => !["leave", "skip", "title", "prompt"].includes(id));
    return { name, errors, slips, code: r.code, opened, ids, own, text };
}

(async () => {
    const names = KB.names().filter((n) => !only || only.includes(n));
    const results = [];
    const queue = names.slice();
    await Promise.all([0, 1, 2, 3].map(async () => { while (queue.length) results.push(await check(queue.shift())); }));
    results.sort((a, b) => names.indexOf(a.name) - names.indexOf(b.name));
    const parts = {}, thumbs = {};
    for (const r of results) {
        if (r.skipped) { console.log("     " + r.name + ": Use makes no puzzle of this type (left out)"); continue; }
        const why = [];
        if (r.errors.length) why.push("the checks: " + r.errors.join(" | "));
        if (r.slips.length) why.push("the script: " + r.slips.map((s) => "line " + s.line + " " + s.text).join(" | "));
        if (r.code) why.push("krolneo: " + r.text.split("\n").slice(-6).join(" / "));
        if (!r.opened) why.push("not open after the click (solved at once, or not opened)");
        if (!r.own.length && r.name !== "custom" && r.name !== "arcade_menu") why.push("no parts beside Leave");
        ok(why.length === 0, r.name + ": Use's puzzle checks clean, compiles, opens and shows " + r.own.length + " parts" + (why.length ? ": " + why.join("; ") : ""));
        if (r.ids.length) parts[r.name] = patterns(r.ids).join(", ");
        const shot = path.join(out, "shots", r.name + ".png");
        if (fs.existsSync(shot)) {
            const pic = readPng(fs.readFileSync(shot));
            const small = writePng(shrink(pic, Math.max(1, Math.floor(pic.w / 320))));
            fs.writeFileSync(path.join(out, "shots", r.name + "-small.png"), small);
            thumbs[r.name] = "types/" + r.name + ".png";
        }
    }
    if (write) {
        const dir = path.join(__dirname, "..", "types");
        fs.mkdirSync(dir, { recursive: true });
        const kept = only ? (globalThis.NeoKitTypesData = (() => { try { require("../js/kit-types.js"); return globalThis.NeoKitTypesData; } catch (e) { return null; } })()) || { parts: {}, thumbs: {} } : { parts: {}, thumbs: {} };
        Object.assign(kept.parts, parts);
        Object.assign(kept.thumbs, thumbs);
        for (const name of Object.keys(thumbs)) fs.copyFileSync(path.join(out, "shots", name + "-small.png"), path.join(dir, name + ".png"));
        const sorted = (o) => Object.fromEntries(Object.keys(o).sort().map((k) => [k, o[k]]));
        fs.writeFileSync(path.join(__dirname, "..", "js", "kit-types.js"), "// Part of the Krolmeister Project (2019-2026).\n// Each puzzle type's part ids and preview picture, as tests/kit-types.js --write found them in krolneo.\n"
            + "(function (root) {\n    root.NeoKitTypesData = " + JSON.stringify({ parts: sorted(kept.parts), thumbs: sorted(kept.thumbs) }, null, 1).replace(/\n/g, "\n    ") + ";\n})(typeof self !== \"undefined\" ? self : globalThis);\n");
        console.log("     written: js/kit-types.js and " + Object.keys(thumbs).length + " pictures in types/");
    }
    console.log(failed ? failed + " failed" : "all held");
    process.exit(failed ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
