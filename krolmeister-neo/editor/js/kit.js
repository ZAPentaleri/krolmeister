// Part of the Krolmeister Project (2019-2026).
// The puzzle kit as the editor sees it: every part a stock puzzle draws (its id and its default box, as the NEO
// engine's kit lays it out), part states and press behavior, each kind's own options, layers, sprite sheets, and the
// math of warped pictures (scale per axis, rotation, skew, flips and four free corners).
//
// The names below are the field names the engine reads (docs/spec/neo-package-format.md, "Puzzles", "Layers",
// "Pictures"). They are kept in this one module so that the editor follows the engine by changing them here.
(function (root) {
    "use strict";
    const K = {};

    // ── field names and choices ─────────────────────────────────────────────────
    // A part's states; the first that holds and has a look of its own (in the part's `looks`) is drawn, in this order.
    K.STATES = ["normal", "disabled", "solved", "wrong", "pressed", "lit", "selected", "correct", "hover"];
    K.STATE_LABELS = { normal: "Normal", hover: "Hover", pressed: "Pressed", lit: "Lit", selected: "Selected", correct: "Correct", wrong: "Wrong", solved: "Solved", disabled: "Disabled" };
    // A look: what a part shows in one state. Unset fields fall back to the normal look, then to the kit's drawing.
    K.LOOK_FIELDS = ["picture", "frame", "color", "shape", "label", "size", "text_color", "offset", "warp"];
    // A part's own fields in a puzzle's `layout`.
    K.PART_FIELDS = ["x", "y", "w", "h", "picture", "frame", "shape", "color", "label", "size", "text_color", "offset", "hidden", "layer", "warp", "press", "release_ms", "sounds", "looks", "marks"];
    K.PRESS = [["momentary", "momentary (released as the pointer lets go)"], ["release_ms", "delayed release"], ["sticky", "sticky (toggles)"], ["latch", "latch (down until a reset)"]];
    K.SOLVE_PARTS = [["keep", "keep as they are"], ["release", "release"], ["lock", "lock"], ["light", "light up"]];
    K.WRONG_PARTS = [["keep", "keep as they are"], ["release", "release"], ["flash", "flash"]];
    K.SOUND_EVENTS = ["press", "release", "wrong", "solved"];
    K.BLENDS = ["normal", "multiply", "screen", "add", "overlay", "darken", "lighten"];
    // Canvas compositing for each blend mode (the editor's preview).
    K.BLEND_CANVAS = { normal: "source-over", multiply: "multiply", screen: "screen", add: "lighter", overlay: "overlay", darken: "darken", lighten: "lighten" };
    K.FLIPS = [["x", "across (left-right)"], ["y", "upside down"], ["xy", "both"]];

    // Settings every puzzle kind takes: [key, label, type, default, choices]. A setting at its default is not written.
    K.BEHAVIOR = [
        ["press", "Press", "choice", "", K.PRESS],
        ["release_ms", "Released after (ms)", "number", 0],
        ["on_solve_parts", "Parts when solved", "choice", "", K.SOLVE_PARTS],
        ["solved_ms", "Shown solved for (ms)", "number", 0],
        ["on_wrong_parts", "Parts when wrong", "choice", "", K.WRONG_PARTS],
        ["flash_ms", "Flash for (ms)", "number", 0],
        ["reset_after_ms", "Reset after a wrong try (ms)", "number", 0],
    ];
    // Each kind's own options, as above.
    K.OPTIONS = {
        code: [
            ["input", "Input", "choice", "dials", [["dials", "dials turned up and down"], ["keys", "a keypad"]]],
            ["wrap", "Dials wrap at the ends", "yesno", true],
            ["turn", "Dials turn by", "choice", "arrows", [["arrows", "clicking the arrows"], ["face", "clicking the dial"], ["drag", "dragging the dial"]]],
            ["drag_step", "Points dragged a symbol", "number", 24],
            ["reverse", "Up turns back", "yesno", false],
            ["dial_check", "Checked", "choice", "try", [["try", "with a Try button"], ["auto", "as soon as every dial is right"]]],
            ["display", "A display of what is typed", "yesno", true],
            ["mask", "The display hides what is typed", "yesno", false],
            ["clear", "A Clear key", "yesno", true],
            ["enter", "An Enter key (else tried at the answer's length)", "yesno", true],
            ["columns", "Keys a row", "number", 3],
            ["key_w", "Key width", "number", 64],
            ["key_h", "Key height", "number", 64],
            ["gap", "Gap between keys", "number", 12],
        ],
        order: [
            ["move", "Pieces move by", "choice", "swap", [["swap", "swapping two"], ["slide", "sliding along to the slot clicked"]]],
            ["lock_right", "A piece stays once in its right slot", "yesno", false],
            ["order_check", "Checked", "choice", "auto", [["auto", "as soon as all are in order"], ["try", "with a Try button"]]],
            ["show_correct", "Pieces in their right slots show as correct", "yesno", false],
        ],
        match: [
            ["many", "A right one may take several", "yesno", false],
            ["match_on_wrong", "A wrong pair", "choice", "keep", [["keep", "keeps the pairs joined"], ["clear", "undoes the pairs joined"]]],
            ["line_color", "Line color", "text", ""],
            ["line_width", "Line width", "number", 3],
        ],
        sequence: [
            ["show", "The order is shown first", "yesno", true],
            ["on_wrong_press", "A wrong press", "choice", "restart", [["restart", "starts over"], ["flash", "flashes and goes on"], ["fail", "fails the try"]]],
        ],
        custom: [],
    };
    // The options of a kind that apply with the puzzle's other settings (a keypad's options only with keys...).
    K.optionsShown = function (z) {
        const keys = z.kind === "code" && z.input === "keys";
        return (K.OPTIONS[z.kind] || []).filter(([k]) => {
            if (z.kind !== "code") return true;
            if (["wrap", "turn", "drag_step", "reverse", "dial_check"].includes(k)) return !keys;
            if (["display", "mask", "clear", "enter", "columns", "key_w", "key_h", "gap"].includes(k)) return keys;
            return true;
        });
    };
    K.allOptions = () => K.BEHAVIOR.concat(...Object.values(K.OPTIONS));
    // The engine's name for an option, where the editor's differs: kinds' options of one name with different
    // defaults, and a match puzzle's `on_wrong`, kept apart from the steps every puzzle runs on a wrong try.
    K.ENGINE_NAME = { match_on_wrong: "on_wrong", dial_check: "check", order_check: "check" };

    // Layers: [key, default]. `locked` is the editor's own and is never written to the game.
    K.LAYER_DEFAULTS = { visible: true, opacity: 1, blend: "normal", offset: [0, 0], clickthrough: false, locked: false };
    // The layers a scene or a puzzle has when the maker has not set its own: the picture underneath, the rest over it.
    K.DEFAULT_LAYERS = {
        scene: [{ id: "backdrop", name: "Backdrop", holds: "picture" }, { id: "places", name: "Places", holds: "items" }],
        puzzle: [{ id: "backdrop", name: "Backdrop", holds: "picture" }, { id: "parts", name: "Parts", holds: "items" }],
    };
    K.newLayer = (id, name) => ({ id, name: name || id, visible: true, when: { any: false, terms: [] }, opacity: 1, blend: "normal",
        offset: [0, 0], warp: null, clickthrough: false, blocks: false, locked: false, picture: "", frame: "", color: "", group: false, layers: [] });

    // Sprite sheets: frames of `frame_w` x `frame_h` read left to right, top to bottom; frames count from 1.
    K.newSprite = (name) => ({ name, picture: "", frame_w: 64, frame_h: 64, frames: 1, ms: 100, loop: true });
    K.frameRect = function (sprite, frame, imgW, imgH) {
        const fw = Math.max(1, Number(sprite.frame_w) || 1), fh = Math.max(1, Number(sprite.frame_h) || 1);
        const cols = Math.max(1, Math.floor((imgW || fw) / fw));
        const i = Math.max(0, (Math.round(Number(frame) || 1) - 1));
        return [(i % cols) * fw, Math.floor(i / cols) * fh, fw, fh];
    };
    K.frameCount = function (sprite, imgW, imgH) {
        const fw = Math.max(1, Number(sprite.frame_w) || 1), fh = Math.max(1, Number(sprite.frame_h) || 1);
        const most = Math.max(1, Math.floor((imgW || fw) / fw) * Math.floor((imgH || fh) / fh));
        return Math.min(most, Math.max(1, Number(sprite.frames) || most));
    };

    // ── the kit's default layout ────────────────────────────────────────────────
    // The UTF-8 length of a text, as Lua's # counts it.
    const bytes = (s) => (typeof TextEncoder !== "undefined" ? new TextEncoder().encode(String(s)).length : Buffer.byteLength(String(s)));
    const pid = (x) => (x && typeof x === "object" ? String(x.id || x.label || "") : String(x));
    const plabel = (x) => (x && typeof x === "object" ? String(x.label || x.id || "") : String(x));

    // The keys of a keypad: the puzzle's own ({ id: the symbol it types, label, ... }), else one for each symbol.
    K.keysOf = function (z) {
        if (Array.isArray(z.keys) && z.keys.length) return z.keys.map((k) => (typeof k === "object" ? k : { id: String(k), label: String(k) }));
        return [...String(z.symbols || "0123456789")].map((ch) => ({ id: ch, label: ch }));
    };
    const num = (v, d) => (v === "" || v == null || !Number.isFinite(Number(v)) ? d : Number(v));

    // Every part a puzzle draws, at the kit's default place: [{ id, x, y, w, h, draw, label, color, target, note }],
    // in the scene's own points (W x H, the game's scene part). `draw` says how the editor sketches it; `target` is
    // the click key krolneo names it by ("puzzle:" + target), where it takes clicks.
    K.layout = function (z, W, H) {
        const out = [];
        const add = (id, x, y, w, h, draw, extra) => out.push(Object.assign({ id, x, y, w, h, draw }, extra || {}));
        const fl = Math.floor;
        if (z.title) add("title", 0, 12, W, 30, "text", { label: z.title, size: 22, bold: true, align: "center" });
        if (z.prompt) add("prompt", 40, 42, W - 80, 40, "text", { label: z.prompt, size: 15, align: "center" });
        if (z.kind === "code" && z.input === "keys") {
            const keys = K.keysOf(z);
            const cols = Math.max(1, num(z.columns, 3));
            const kw = num(z.key_w, 64), kh = num(z.key_h, 64), gap = num(z.gap, 12);
            const rows = Math.ceil(keys.length / cols);
            const gw = cols * kw + (cols - 1) * gap, gh = rows * kh + (rows - 1) * gap;
            const display = z.display !== false;
            const buttons = (z.clear !== false ? 1 : 0) + (z.enter !== false ? 1 : 0);
            const total = (display ? 72 : 0) + gh + (buttons > 0 ? 60 : 0);
            const x0 = fl((W - gw) / 2), y0 = fl((H - total) / 2) + 20;
            let y = y0;
            if (display) { add("display", x0, y, gw, 56, "display", { label: "" }); y += 72; }
            keys.forEach((k, i) => add("key:" + (i + 1), x0 + (i % cols) * (kw + gap), y + fl(i / cols) * (kh + gap), kw, kh, "key",
                { label: plabel(k), color: k.color, picture: k.picture, target: "key:" + (i + 1) }));
            y += gh + 16;
            const bw = buttons === 2 ? fl((gw - gap) / 2) : gw;
            let bx = x0;
            if (z.clear !== false) { add("clear", bx, y, bw, 44, "button", { label: "Clear", target: "clear" }); bx += bw + gap; }
            if (z.enter !== false) add("enter", bx, y, bw, 44, "button", { label: "Enter", target: "enter" });
        } else if (z.kind === "code") {
            const n = Number(z.length) > 0 ? Number(z.length) : bytes(z.answer == null ? "" : z.answer);
            const dw = 64, gap = 14;
            const total = n * dw + (n - 1) * gap;
            const x0 = fl((W - total) / 2), y0 = fl(H / 2) - 60;
            const syms = [...String(z.symbols || "0123456789")];
            const arrows = !z.turn || z.turn === "arrows";
            for (let i = 1; i <= n; i++) {
                const x = x0 + (i - 1) * (dw + gap);
                if (arrows) add("up:" + i, x, y0, dw, 34, "up", { target: "up:" + i });
                add("dial:" + i, x, y0 + 40, dw, 80, "dial", z.turn === "face" ? { label: syms[0] || "?", target: "dial:" + i } : { label: syms[0] || "?" });
                if (arrows) add("down:" + i, x, y0 + 126, dw, 34, "down", { target: "down:" + i });
            }
            if (z.dial_check !== "auto") add("try", fl(W / 2) - 60, y0 + 178, 120, 34, "button", { label: "Try", target: "try" });
        } else if (z.kind === "order") {
            const pieces = z.pieces || [];
            const n = pieces.length;
            const pw = Math.min(110, fl((W - 60) / Math.max(1, n)) - 10);
            const ph = num(z.piece_height, 110);
            const total = n * pw + (n - 1) * 10;
            const x0 = fl((W - total) / 2), y0 = fl((H - ph) / 2);
            for (let i = 1; i <= n; i++) {
                const pc = pieces[i - 1];
                add("slot:" + i, x0 + (i - 1) * (pw + 10), y0, pw, ph, "piece", { label: plabel(pc), color: pc && pc.color, picture: pc && pc.picture, target: "piece:" + i });
            }
            if (z.order_check === "try") add("try", fl(W / 2) - 60, y0 + ph + 30, 120, 34, "button", { label: "Try", target: "try" });
            // (A piece's look, wherever it lies: not a place of its own.)
            pieces.forEach((pc) => out.push({ id: "piece:" + pid(pc), look: true, label: plabel(pc), x: 0, y: 0, w: 0, h: 0, draw: "piece" }));
        } else if (z.kind === "match") {
            const left = z.left || [], right = z.right || [];
            const rowH = Math.min(48, fl((H - 110) / Math.max(1, Math.max(left.length, right.length))));
            const rowY = (i) => 80 + (i - 1) * (rowH + 6);
            const lx = 60, rx = W - 60 - 200, w = 200;
            left.forEach((x, i) => add("left:" + (i + 1), lx, rowY(i + 1), w, rowH, "row", { label: plabel(x), target: "left:" + (i + 1) }));
            right.forEach((x, i) => add("right:" + (i + 1), rx, rowY(i + 1), w, rowH, "row", { label: plabel(x), target: "right:" + (i + 1) }));
        } else if (z.kind === "sequence") {
            const buttons = z.buttons || [];
            const n = buttons.length;
            const bw = Math.min(110, fl((W - 60) / Math.max(1, n)) - 12);
            const total = n * bw + (n - 1) * 12;
            const x0 = fl((W - total) / 2), y0 = fl(H / 2) - bw / 2;
            buttons.forEach((b, i) => add("button:" + pid(b), x0 + i * (bw + 12), y0, bw, bw, "circle",
                { label: plabel(b), color: (b && b.color) || pid(b), picture: b && b.picture, target: "button:" + pid(b) }));
            if (Number(z.time_ms) > 0) add("timebar", 60, H - 60, W - 120, 14, "bar", { note: "shown while the buttons are pressed against the time" });
        }
        if (z.leave !== false) add("leave", W - 106, H - 42, 96, 32, "button", { label: "Leave", target: "leave" });
        add("skip", 10, H - 42, 96, 32, "button", { label: "Skip", target: "skip", note: "shown after the wrong tries a Skip needs" });
        return out;
    };

    // A part as drawn: the kit's default with the puzzle's layout over it, and the look of a state over that.
    K.effective = function (part, override, state) {
        const o = override || {};
        const e = Object.assign({}, part);
        for (const k of ["x", "y", "w", "h"]) if (typeof o[k] === "number" && Number.isFinite(o[k])) e[k] = o[k];
        for (const k of ["picture", "frame", "shape", "color", "label", "size", "text_color", "layer", "press", "release_ms"]) if (o[k] !== undefined && o[k] !== "" && o[k] !== null) e[k] = o[k];
        if (o.no_label) e.label = "";
        if (o.hidden) e.hidden = true;
        if (o.warp) e.warp = o.warp;
        e.offset = Array.isArray(o.offset) ? [Number(o.offset[0]) || 0, Number(o.offset[1]) || 0] : [0, 0];
        const look = state && state !== "normal" && o.looks && o.looks[state];
        if (look) {
            for (const k of ["picture", "frame", "shape", "color", "label", "size", "text_color"]) if (look[k] !== undefined && look[k] !== "" && look[k] !== null) e[k] = look[k];
            if (look.warp) e.warp = look.warp;
            if (Array.isArray(look.offset)) e.offset = [Number(look.offset[0]) || 0, Number(look.offset[1]) || 0];
        }
        return e;
    };

    // ── warped pictures ─────────────────────────────────────────────────────────
    // A warp: { sx, sy (scale each axis), rotate (degrees), skew: [x, y] (degrees), flip: "x" | "y" | "xy",
    // alpha (0-1), origin: [x, y] (the point it turns about, from the box's top left; its middle if not said),
    // quad: [x1, y1, ... x4, y4]
    // (top left, top right, bottom right, bottom left: the corners placed freely), src: [x, y, w, h] (part of the
    // picture) }.
    K.hasWarp = (w) => !!w && Object.keys(w).some((k) => w[k] !== undefined && w[k] !== null && w[k] !== "");
    K.isQuad = (w) => !!w && Array.isArray(w.quad) && w.quad.length === 8 && w.quad.every((v) => Number.isFinite(Number(v)));
    const rad = (d) => (Number(d) || 0) * Math.PI / 180;
    const mul = (a, b) => [a[0] * b[0] + a[2] * b[1], a[1] * b[0] + a[3] * b[1], a[0] * b[2] + a[2] * b[3], a[1] * b[2] + a[3] * b[3],
        a[0] * b[4] + a[2] * b[5] + a[4], a[1] * b[4] + a[3] * b[5] + a[5]];
    // The affine matrix [a, b, c, d, e, f] (as a canvas's transform) a box's drawing is warped by (quad aside).
    K.warpMatrix = function (box, w) {
        w = w || {};
        const [x, y, bw, bh] = box;
        const o = Array.isArray(w.origin) ? [x + (Number(w.origin[0]) || 0), y + (Number(w.origin[1]) || 0)] : [x + bw / 2, y + bh / 2];
        const fx = w.flip === "x" || w.flip === "xy" ? -1 : 1, fy = w.flip === "y" || w.flip === "xy" ? -1 : 1;
        const sx = (w.sx == null || w.sx === "" ? 1 : Number(w.sx)) * fx, sy = (w.sy == null || w.sy === "" ? 1 : Number(w.sy)) * fy;
        const sk = Array.isArray(w.skew) ? w.skew : [0, 0];
        const r = rad(w.rotate), c = Math.cos(r), s = Math.sin(r);
        let m = [1, 0, 0, 1, o[0], o[1]];
        m = mul(m, [c, s, -s, c, 0, 0]);
        m = mul(m, [1, Math.tan(rad(sk[1])), Math.tan(rad(sk[0])), 1, 0, 0]);
        m = mul(m, [sx, 0, 0, sy, 0, 0]);
        m = mul(m, [1, 0, 0, 1, -o[0], -o[1]]);
        return m;
    };
    K.apply = (m, x, y) => [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]];
    K.invert = function (m) {
        const det = m[0] * m[3] - m[1] * m[2];
        if (!det) return [1, 0, 0, 1, 0, 0];
        return [m[3] / det, -m[1] / det, -m[2] / det, m[0] / det, (m[2] * m[5] - m[3] * m[4]) / det, (m[1] * m[4] - m[0] * m[5]) / det];
    };
    // The perspective map from the unit square to a quad (top left, top right, bottom right, bottom left).
    K.homography = function (q) {
        const [x0, y0, x1, y1, x2, y2, x3, y3] = q.map(Number);
        const dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3;
        const dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;
        let g = 0, hh = 0;
        if (Math.abs(dx3) > 1e-9 || Math.abs(dy3) > 1e-9) {
            const den = dx1 * dy2 - dx2 * dy1 || 1e-9;
            g = (dx3 * dy2 - dx2 * dy3) / den;
            hh = (dx1 * dy3 - dx3 * dy1) / den;
        }
        return [x1 - x0 + g * x1, x3 - x0 + hh * x3, x0, y1 - y0 + g * y1, y3 - y0 + hh * y3, y0, g, hh];
    };
    K.mapH = function (Hm, u, v) {
        const d = Hm[6] * u + Hm[7] * v + 1;
        return [(Hm[0] * u + Hm[1] * v + Hm[2]) / d, (Hm[3] * u + Hm[4] * v + Hm[5]) / d];
    };
    // The four corners a box is drawn at, warped (top left, top right, bottom right, bottom left).
    K.corners = function (box, w) {
        if (K.isQuad(w)) return [0, 2, 4, 6].map((i) => [Number(w.quad[i]), Number(w.quad[i + 1])]);
        const [x, y, bw, bh] = box;
        const m = K.warpMatrix(box, w);
        return [[x, y], [x + bw, y], [x + bw, y + bh], [x, y + bh]].map(([a, b]) => K.apply(m, a, b));
    };
    // Moves a warp with its box (the free corners are in the scene's points).
    K.moveWarp = function (w, dx, dy) {
        if (!w) return w;
        if (K.isQuad(w)) w.quad = w.quad.map((v, i) => Number(v) + (i % 2 ? dy : dx));
        return w;
    };

    root.NeoKit = K;
    if (typeof module !== "undefined") module.exports = K;
})(typeof self !== "undefined" ? self : globalThis);
