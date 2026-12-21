// Part of the Krolmeister Project (2019-2026).
// Cutscenes in the project (docs/spec/neo-package-format.md, "Cutscenes"): the data model, what a cutscene shows at a
// time (the same numbers as the runtime's 54_cutscenes_and_schedules.lua: easing, paths, keys, the camera), the
// manifest and Lua they compile to, their checks, the steps and conditions they add and their part in the
// progression chart. The timeline page is js/cutscene-editor.js.
//
// In neo-project.json:
//   cutscenes: [{ id, title, note, under ("scene" | "color" | "backdrop"), color, backdrop, stage: [w, h], length,
//                 skip ("yes" | "no" | "seen"), resume ("start" | "after"), bars, bar, music_after ("keep" | "scene"),
//                 enter (a scene's id), once, when (a condition), then (steps),
//                 tracks: [{ id, kind, ... the track's own values, keys: [{ at, ease, path, smooth, ... }] }] }]
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const L = F.luaString;

    const C = {};
    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});
    const cond = (v) => (v && Array.isArray(v.terms) ? { any: !!v.any, terms: v.terms } : F.newCondition());
    const num = (v) => (v === "" || v == null || !Number.isFinite(Number(v)) ? null : Number(v));

    // ── the tracks ─────────────────────────────────────────────────────────────
    // Each kind: its label, its own values (with their defaults), the values its keys set, and whether its keys are
    // moments (events: something happens at the key) or values that move between keys.
    C.KINDS = {
        picture: { label: "Picture", own: { picture: "", x: 0, y: 0, w: "", h: "" }, keys: ["x", "y", "w", "h", "scale", "rotate", "opacity", "frame", "picture", "flip"], moves: true },
        shape: { label: "Shape", own: { shape: "box", color: "stone", label: "", x: 0, y: 0, w: 120, h: 120 }, keys: ["x", "y", "w", "h", "scale", "rotate", "opacity", "shape", "color"], moves: true },
        text: { label: "Text", own: { text: "", size: 32, color: "white", align: 0, x: 0, y: 0, w: 600, h: 80 }, keys: ["x", "y", "w", "h", "scale", "opacity", "text", "color", "size"], moves: true },
        film: { label: "Film", own: { film: "", sound: "", x: 0, y: 0, w: "", h: "" }, keys: ["x", "y", "w", "h", "scale", "opacity", "frame"], moves: true },
        place: { label: "Click place", own: { place: "", keep: false }, keys: ["x", "y", "opacity", "frame", "picture", "hidden"], moves: true },
        camera: { label: "Camera", own: {}, keys: ["x", "y", "zoom"], moves: true },
        fade: { label: "Fade", own: { color: "black" }, keys: ["opacity", "color"], moves: true },
        view: { label: "Panorama view", own: {}, keys: ["yaw", "pitch", "zoom", "fov"], moves: true },
        caption: { label: "Captions", own: { who: "narrator" }, keys: ["who", "text", "line", "filter", "ms", "wait"] },
        sound: { label: "Sound", own: { sound: "", sound_kind: "effects" }, keys: ["sound", "volume", "loop", "fade", "stop"] },
        music: { label: "Music", own: {}, keys: ["music", "volume", "fade", "stop"] },
        layer: { label: "Layer", own: { layer: "", owner: "" }, keys: ["does", "opacity", "x", "y", "ms", "visible"] },
        flags: { label: "Flags", own: {}, keys: ["set"] },
        steps: { label: "Steps", own: {}, keys: ["steps"] },
        wait: { label: "Wait for a click", own: {}, keys: ["text", "ms"] },
    };
    C.EASINGS = ["linear", "in", "out", "in_out", "smooth", "back", "bounce", "cut"];
    C.EASING_NAMES = { linear: "linear", in: "ease in", out: "ease out", in_out: "ease in and out", smooth: "smooth", back: "overshoot", bounce: "bounce", cut: "cut (jump at the key)" };
    C.NUMBERS = new Set(["x", "y", "w", "h", "scale", "rotate", "opacity", "frame", "zoom", "volume", "size", "yaw", "pitch", "fov"]);
    C.DEFAULTS = { opacity: 1, scale: 1, rotate: 0, zoom: 1 };
    C.isMoving = (kind) => !!(C.KINDS[kind] && C.KINDS[kind].moves);
    C.isElement = (kind) => kind === "picture" || kind === "shape" || kind === "text" || kind === "film";

    C.newKey = (at) => ({ at: Math.max(0, Math.round(Number(at) || 0)) });
    C.newTrack = (kind, id) => Object.assign({ id, kind }, JSON.parse(JSON.stringify((C.KINDS[kind] || C.KINDS.picture).own)), { keys: [] });
    C.newCutscene = (id) => ({ id, title: "", note: "", under: "scene", color: "black", backdrop: "", stage: ["", ""], length: "",
        skip: "yes", resume: "start", bars: 0, bar: false, music_after: "keep", enter: "", once: true, when: F.newCondition(), then: [], tracks: [] });

    C.normalizeCutscene = function (c) {
        const x = fill(C.newCutscene(c.id || ""), c);
        x.when = cond(x.when);
        x.then = arr(x.then);
        x.stage = Array.isArray(x.stage) ? [x.stage[0] == null ? "" : x.stage[0], x.stage[1] == null ? "" : x.stage[1]] : ["", ""];
        x.tracks = arr(x.tracks).map((t, i) => {
            const tr = fill(C.newTrack(t.kind || "picture", t.id || (t.kind || "track") + (i + 1)), t);
            tr.keys = arr(tr.keys).map((k) => {
                const key = fill(C.newKey(k.at), k);
                if (tr.kind === "steps") key.steps = arr(key.steps);
                if (tr.kind === "flags") key.set = (key.set && !Array.isArray(key.set) && typeof key.set === "object" ? Object.entries(key.set).map(([name, value]) => ({ name, value })) : arr(key.set)).map((f) => fill({ name: "", value: true }, f));
                return key;
            });
            return tr;
        });
        return x;
    };

    // ── what a cutscene shows at a time (the runtime computes the same) ─────────
    const clamp01 = (k) => (k < 0 ? 0 : k > 1 ? 1 : k);
    function bounceOut(k) {
        const n = 7.5625, d = 2.75;
        if (k < 1 / d) return n * k * k;
        if (k < 2 / d) { k -= 1.5 / d; return n * k * k + 0.75; }
        if (k < 2.5 / d) { k -= 2.25 / d; return n * k * k + 0.9375; }
        k -= 2.625 / d;
        return n * k * k + 0.984375;
    }
    function bezier(c, k) {
        const x1 = Number(c[0]) || 0, y1 = Number(c[1]) || 0, x2 = c[2] == null ? 1 : Number(c[2]), y2 = c[3] == null ? 1 : Number(c[3]);
        const at = (a, b, s) => 3 * a * (1 - s) * (1 - s) * s + 3 * b * (1 - s) * s * s + s * s * s;
        let lo = 0, hi = 1;
        for (let i = 0; i < 30; i++) { const mid = (lo + hi) / 2; if (at(x1, x2, mid) < k) lo = mid; else hi = mid; }
        return at(y1, y2, (lo + hi) / 2);
    }
    C.ease = function (name, k) {
        k = clamp01(k);
        if (Array.isArray(name)) return bezier(name, k);
        switch (name) {
            case undefined: case null: case "": case "linear": return k;
            case "in": return k * k * k;
            case "out": { const u = 1 - k; return 1 - u * u * u; }
            case "in_out": { if (k < 0.5) return 4 * k * k * k; const u = -2 * k + 2; return 1 - u * u * u / 2; }
            case "smooth": return k * k * (3 - 2 * k);
            case "back": { const c1 = 1.70158, u = k - 1; return 1 + (c1 + 1) * u * u * u + c1 * u * u; }
            case "bounce": return bounceOut(k);
            case "cut": return k >= 1 ? 1 : 0;
        }
        return k;
    };
    C.pathPoint = function (x0, y0, via, x1, y1, k, smooth) {
        const pts = [[x0, y0]];
        const v = arr(via);
        for (let i = 0; i + 1 < v.length; i += 2) pts.push([Number(v[i]) || 0, Number(v[i + 1]) || 0]);
        pts.push([x1, y1]);
        if (pts.length === 2) return [x0 + (x1 - x0) * k, y0 + (y1 - y0) * k];
        const lens = [];
        let total = 0;
        for (let i = 0; i < pts.length - 1; i++) {
            const dx = pts[i + 1][0] - pts[i][0], dy = pts[i + 1][1] - pts[i][1];
            lens[i] = Math.sqrt(dx * dx + dy * dy);
            total += lens[i];
        }
        if (total <= 0) return [x1, y1];
        let d = k * total, i = 0;
        while (i < lens.length - 1 && d > lens[i]) { d -= lens[i]; i++; }
        const u = lens[i] > 0 ? Math.min(1, d / lens[i]) : 1;
        const p1 = pts[i], p2 = pts[i + 1];
        if (smooth === false) return [p1[0] + (p2[0] - p1[0]) * u, p1[1] + (p2[1] - p1[1]) * u];
        const p0 = pts[i - 1] || p1, p3 = pts[i + 2] || p2;
        const u2 = u * u, u3 = u2 * u;
        const cr = (a, b, c, e) => 0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - e) * u2 + (3 * b - a - 3 * c + e) * u3);
        return [cr(p0[0], p1[0], p2[0], p3[0]), cr(p0[1], p1[1], p2[1], p3[1])];
    };
    // A key's value as the runtime reads it: numbers as numbers, an empty field as no value.
    const has = (k, name) => k[name] !== undefined && k[name] !== null && k[name] !== "";
    const val = (k, name) => (C.NUMBERS.has(name) && typeof k[name] === "string" && Number.isFinite(Number(k[name])) ? Number(k[name]) : k[name]);
    C.sortedKeys = (tr) => arr(tr.keys).map((k, i) => ({ k, i })).sort((a, b) => (Number(a.k.at) || 0) - (Number(b.k.at) || 0) || a.i - b.i).map((e) => e.k);
    C.value = function (tr, name, t, base) {
        const keys = C.sortedKeys(tr);
        let prev = null, next = null;
        for (const k of keys) {
            if (!has(k, name)) continue;
            if ((Number(k.at) || 0) <= t) prev = k; else { next = k; break; }
        }
        let v0 = prev ? val(prev, name) : undefined;
        if (v0 === undefined) v0 = base;
        if (!next || !C.NUMBERS.has(name) || typeof val(next, name) !== "number") return v0;
        if (typeof v0 !== "number") return v0;
        const t0 = prev ? Number(prev.at) || 0 : 0, t1 = Number(next.at) || 0;
        if (t1 <= t0) return val(next, name);
        return v0 + (val(next, name) - v0) * C.ease(next.ease, (t - t0) / (t1 - t0));
    };
    C.position = function (tr, t, bx, by) {
        const keys = C.sortedKeys(tr);
        let prev = null, next = null;
        for (const k of keys) {
            if (!has(k, "x") && !has(k, "y")) continue;
            if ((Number(k.at) || 0) <= t) prev = k; else { next = k; break; }
        }
        let x0 = bx, y0 = by;
        for (const k of keys) {
            if ((Number(k.at) || 0) > t) break;
            if (has(k, "x")) x0 = val(k, "x");
            if (has(k, "y")) y0 = val(k, "y");
        }
        if (!next) return [x0, y0];
        const x1 = has(next, "x") ? val(next, "x") : x0, y1 = has(next, "y") ? val(next, "y") : y0;
        const t0 = prev ? Number(prev.at) || 0 : 0, t1 = Number(next.at) || 0;
        if (t1 <= t0) return [x1, y1];
        return C.pathPoint(x0, y0, next.path, x1, y1, C.ease(next.ease, (t - t0) / (t1 - t0)), next.smooth);
    };
    const own = (tr, n) => (tr[n] === "" || tr[n] == null ? undefined : tr[n]);
    const ownNum = (tr, n) => (tr[n] === "" || tr[n] == null || !Number.isFinite(Number(tr[n])) ? undefined : Number(tr[n]));
    C.element = function (tr, t) {
        const keys = C.sortedKeys(tr);
        const first = keys.length ? Number(keys[0].at) || 0 : 0;
        if (t < first) return null;
        const [x, y] = C.position(tr, t, ownNum(tr, "x") || 0, ownNum(tr, "y") || 0);
        const e = { kind: tr.kind, id: tr.id, x, y };
        for (const n of ["w", "h", "scale", "rotate", "opacity", "frame", "size"]) {
            let base = ownNum(tr, n);
            if (base === undefined) base = C.DEFAULTS[n];
            e[n] = C.value(tr, n, t, base);
        }
        for (const n of ["picture", "text", "color", "shape", "label", "flip", "visible"]) e[n] = C.value(tr, n, t, own(tr, n));
        if (e.visible === false) return null;
        if (e.opacity == null) e.opacity = 1;
        if (e.scale == null) e.scale = 1;
        return e;
    };
    C.placeLook = function (tr, t) {
        const keys = C.sortedKeys(tr);
        const first = keys.length ? Number(keys[0].at) || 0 : 0;
        if (t < first) return {};
        const look = { frame: C.value(tr, "frame", t, undefined), opacity: C.value(tr, "opacity", t, undefined),
            picture: C.value(tr, "picture", t, undefined), hidden: C.value(tr, "hidden", t, undefined) };
        const [x, y] = C.position(tr, t, 0, 0);
        if (x !== 0 || y !== 0) { look.dx = x; look.dy = y; }
        return look;
    };
    // A panorama's view by a "view" track at t, as the runtime's R.cut_view: { yaw, pitch, fov }, or null before its
    // first key. base: the view it begins from; ownFov: the panorama's own field of view (what `zoom` divides).
    C.view = function (tr, t, base, ownFov) {
        const keys = C.sortedKeys(tr);
        if (!keys.length || t < (Number(keys[0].at) || 0)) return null;
        const yaw = C.value(tr, "yaw", t, base.yaw), pitch = C.value(tr, "pitch", t, base.pitch);
        let fov = C.value(tr, "fov", t, undefined);
        const zoom = C.value(tr, "zoom", t, undefined);
        let fat = -1, zat = -1;
        for (const k of keys) { const at = Number(k.at) || 0; if (at <= t) { if (has(k, "fov")) fat = at; if (has(k, "zoom")) zat = at; } }
        if (zoom != null && (fov == null || zat > fat)) fov = (ownFov || 75) / Math.max(0.05, zoom);
        return { yaw, pitch, fov: fov == null ? base.fov : fov };
    };
    // The view a panorama scene begins with (its first facing's direction, else its start), as the runtime has it.
    C.startView = function (scene) {
        const pn = scene && scene.panorama;
        if (!pn) return null;
        const fov = Number(pn.fov) || 75;
        const f = scene.facings && scene.facings[0];
        if (f && f.yaw !== undefined && f.yaw !== "") return { yaw: Number(f.yaw) || 0, pitch: Number(f.pitch) || 0, fov };
        return { yaw: Number(pn.start_yaw) || 0, pitch: Number(pn.start_pitch) || 0, fov };
    };

    // The stage's size: the cutscene's, its backdrop's (sizeOf(name) -> [w, h] or null), else the scene's part.
    C.stage = function (cut, area, sizeOf) {
        const w = num(cut.stage && cut.stage[0]), h = num(cut.stage && cut.stage[1]);
        if (w && h) return [w, h];
        if (cut.under === "backdrop" && cut.backdrop && sizeOf) { const s = sizeOf(cut.backdrop); if (s) return s; }
        return [area[0], area[1]];
    };
    C.camera = function (cut, t, area, sizeOf) {
        const [sw, sh] = C.stage(cut, area, sizeOf);
        const cam = cut.tracks.find((tr) => tr.kind === "camera");
        let cx = sw / 2, cy = sh / 2, zoom = 1;
        if (cam) {
            [cx, cy] = C.position(cam, t, ownNum(cam, "x") === undefined ? cx : ownNum(cam, "x"), ownNum(cam, "y") === undefined ? cy : ownNum(cam, "y"));
            zoom = C.value(cam, "zoom", t, ownNum(cam, "zoom") === undefined ? 1 : ownNum(cam, "zoom"));
        }
        const fit = Math.max(area[0] / sw, area[1] / sh);
        return { cx, cy, s: fit * Math.max(0.05, zoom), zoom, stage: [sw, sh] };
    };
    C.captionEstimate = (text) => 900 + 45 * String(text || "").length;
    // How long a key lasts on the timeline (a caption's reading time, a fade's or a move's ms), 0 for a moment.
    C.keySpan = function (tr, k) {
        if (tr.kind === "caption") return num(k.ms) != null ? num(k.ms) : C.captionEstimate(k.text);
        if (tr.kind === "layer") return num(k.ms) || 0;
        if (tr.kind === "sound" || tr.kind === "music") return num(k.fade) || 0;
        if (tr.kind === "wait") return 0;
        return 0;
    };
    C.length = function (cut) {
        if (num(cut.length) != null) return num(cut.length);
        let last = 0;
        for (const tr of cut.tracks) for (const k of tr.keys) {
            const at = Number(k.at) || 0;
            let d = num(k.ms) || 0;
            if (tr.kind === "caption") d = C.keySpan(tr, k);
            if (tr.kind === "sound" || tr.kind === "music") d = num(k.fade) || 0;
            last = Math.max(last, at + d);
        }
        return last;
    };
    // Everything a cutscene shows at t, as the runtime's neo.cutscene.state gives it.
    C.state = function (cut, t, area, sizeOf, scene) {
        const cam = C.camera(cut, t, area, sizeOf);
        const out = { camera: { x: cam.cx, y: cam.cy, zoom: Math.max(0.05, cam.zoom), scale: cam.s, stage: cam.stage }, elements: [], places: [], fades: [], captions: [], views: [] };
        const start = C.startView(scene) || { yaw: 0, pitch: 0, fov: 75 };
        for (const tr of cut.tracks) {
            if (C.isElement(tr.kind)) { const e = C.element(tr, t); if (e) out.elements.push(e); }
            else if (tr.kind === "place") out.places.push(Object.assign({ id: tr.id, track: tr }, C.placeLook(tr, t)));
            else if (tr.kind === "view") { const v = C.view(tr, t, start, scene && scene.panorama ? Number(scene.panorama.fov) || 75 : 75); if (v) out.views.push(Object.assign({ id: tr.id }, v)); }
            else if (tr.kind === "fade") out.fades.push({ id: tr.id, color: C.value(tr, "color", t, own(tr, "color")) || "black", opacity: C.value(tr, "opacity", t, ownNum(tr, "opacity") || 0) || 0 });
            else if (tr.kind === "caption") {
                for (const k of tr.keys) {
                    const at = Number(k.at) || 0;
                    if (t >= at && t < at + C.keySpan(tr, k)) out.captions.push({ who: k.who || tr.who || "narrator", text: k.text || "", line: k.line || "" });
                }
            }
        }
        return out;
    };
    // The test aid's lines for a state (90_test_aids.lua, "cutscene_state"), for comparing with the runtime's.
    C.stateLines = function (st) {
        const n = (v) => (typeof v === "number" && Number.isFinite(v) ? v.toFixed(3) : "-");
        const lines = ["camera " + n(st.camera.x) + " " + n(st.camera.y) + " " + n(st.camera.zoom)];
        for (const e of st.elements) lines.push(["element", e.id, n(e.x), n(e.y), n(e.w), n(e.h), n(e.scale), n(e.rotate), n(e.opacity), n(e.frame)].join(" "));
        for (const l of st.places) lines.push("place " + l.id + " " + n(l.dx) + " " + n(l.dy));
        for (const f of st.fades) lines.push("fade " + f.id + " " + n(f.opacity));
        for (const v of st.views || []) lines.push("view " + v.id + " " + n(v.yaw) + " " + n(v.pitch) + " " + n(v.fov));
        return lines;
    };

    // ── compiling ──────────────────────────────────────────────────────────────
    const handlerName = (cut, what) => "cutscene." + cut.id + "." + what;
    C.handlerName = handlerName;
    const plain = (v) => (v === "" || v == null ? undefined : v);
    // A key as the manifest has it: empty fields left out, numbers as numbers; steps and flags as the runtime takes them.
    function keyData(cut, tr, k, ki) {
        const out = { at: Math.max(0, Math.round(Number(k.at) || 0)) };
        for (const [name, v] of Object.entries(k)) {
            if (name === "at" || name === "steps" || name === "set" || name === "handler_name" || v === "" || v == null) continue;
            const yesNo = v === true || v === "true";
            if (name === "path") { if (Array.isArray(v) && v.length >= 2) out.path = v.map(Number); continue; }
            if (name === "ease") { if (v !== "linear") out.ease = v; continue; }
            if (name === "smooth") { if (v === false || v === "false") out.smooth = false; continue; }
            if (C.NUMBERS.has(name) || name === "ms" || name === "fade") { const x = num(v); if (x != null) out[name] = x; continue; }
            if (name === "loop" || name === "stop") { if (yesNo) out[name] = true; continue; }
            if (name === "visible" || name === "hidden") { out[name] = yesNo; continue; }
            if (name === "wait") { if (!yesNo) out.wait = false; continue; }
            out[name] = v;
        }
        if (tr.kind === "flags") {
            const set = {};
            for (const f of arr(k.set)) if (f.name) set[f.name] = f.value === false || f.value === "false" ? false : (f.value === true || f.value === "true" || f.value == null || f.value === "" ? true : f.value);
            out.set = set;
        }
        if (tr.kind === "steps" && arr(k.steps).length) out.handler = handlerName(cut, tr.id + "." + (ki + 1));
        else if (tr.kind === "steps" && k.handler_name) out.handler = k.handler_name;
        return out;
    }
    // (A track's own values the runtime takes the same when they are left out, by kind: not written.)
    const RUNTIME_SAME = { color: { text: "white", fade: "black", shape: "stone" }, align: { "*": 0 }, size: { text: 32 },
        shape: { shape: "box" }, sound_kind: { "*": "effects" }, who: { caption: "narrator" }, x: { "*": 0 }, y: { "*": 0 } };
    C.runtimeSame = (kind, k, v) => RUNTIME_SAME[k] !== undefined && String(RUNTIME_SAME[k][kind] === undefined ? RUNTIME_SAME[k]["*"] : RUNTIME_SAME[k][kind]) === String(v);
    C.manifestData = function (cut) {
        const d = {};
        if (cut.title) d.title = cut.title;
        if (cut.under === "color") { d.under = "color"; d.color = cut.color || "black"; }
        if (cut.under === "backdrop") { d.under = "color"; d.color = cut.color || "black"; if (cut.backdrop) d.backdrop = cut.backdrop; }
        const w = num(cut.stage[0]), h = num(cut.stage[1]);
        if (w && h) d.stage = [w, h];
        if (num(cut.length) != null) d.length = num(cut.length);
        if (cut.skip === "no") d.skip = false;
        if (cut.skip === "seen") d.skip = "seen";
        if (cut.resume === "after") d.resume = "after";
        if (num(cut.bars)) d.bars = num(cut.bars);
        if (cut.bar) d.bar = true;
        if (cut.music_after === "scene") d.music_after = "scene";
        if (cut.enter) { d.enter = cut.enter; if (cut.once === false) d.once = false; }
        if (cut.when && cut.when.terms.length) d.when = handlerName(cut, "when");
        else if (cut.when_handler) d.when = cut.when_handler;
        if (cut.then.length) d.then = handlerName(cut, "then");
        else if (cut.then_handler) d.then = cut.then_handler;
        d.tracks = cut.tracks.map((tr) => {
            const t = { id: tr.id, kind: tr.kind };
            for (const [k, v] of Object.entries(tr)) {
                if (k === "id" || k === "kind" || k === "keys" || plain(v) === undefined || typeof v === "object") continue;
                if (k === "keep") { if (v) t.keep = true; continue; }
                if (C.runtimeSame(tr.kind, k, v)) continue;
                t[k] = C.NUMBERS.has(k) || k === "align" ? (num(v) != null ? num(v) : v) : v;
            }
            t.keys = C.sortedKeys(tr).map((k) => keyData(cut, tr, k, tr.keys.indexOf(k)));
            return t;
        });
        return d;
    };
    C.compileLua = function (p, out) {
        const lines = [];
        for (const cut of p.cutscenes) {
            if (!cut.id) continue;
            for (const tr of cut.tracks) {
                if (tr.kind !== "steps") continue;
                tr.keys.forEach((k, i) => {
                    if (arr(k.steps).length) lines.push("neo.on(" + L(handlerName(cut, tr.id + "." + (i + 1))) + ", " + F.stepsLua(p, k.steps, "", "") + ")");
                });
            }
            if (cut.then.length) lines.push("neo.on(" + L(handlerName(cut, "then")) + ", " + F.stepsLua(p, cut.then, "", "") + ")");
            if (cut.when && cut.when.terms.length) lines.push("neo.on(" + L(handlerName(cut, "when")) + ", function() return " + F.conditionExpr(cut.when) + " end)");
        }
        if (!lines.length) return;
        out.push("-- Cutscenes: their steps (the manifest's cutscenes name them).");
        out.push(...lines, "");
    };
    C.compileManifest = function (p, m) {
        const list = p.cutscenes.filter((c) => c.id);
        if (!list.length) return;
        m.cutscenes = {};
        for (const cut of list) m.cutscenes[cut.id] = C.manifestData(cut);
    };
    // A hand-written game's manifest read into the project (its cutscenes' steps are its own handlers).
    C.adopt = function (m, p) {
        const raw = m && m.cutscenes;
        if (!raw || typeof raw !== "object") return;
        for (const [id, d] of Object.entries(raw)) {
            const cut = C.normalizeCutscene(Object.assign({}, d, { id }));
            if (d.under === "color" && d.backdrop) cut.under = "backdrop";
            if (d.skip === false) cut.skip = "no";
            if (d.skip === "seen") cut.skip = "seen";
            if (typeof d.when === "string") cut.when_handler = d.when;
            if (typeof d.then === "string") cut.then_handler = d.then;
            cut.when = F.newCondition(); cut.then = [];
            for (const tr of cut.tracks) for (const k of tr.keys) {
                if (tr.kind === "flags" && k.set && !Array.isArray(k.set)) k.set = Object.entries(k.set).map(([name, value]) => ({ name, value }));
                if (tr.kind === "steps") { k.steps = k.steps || []; if (typeof k.handler === "string" && !k.steps.length) k.handler_name = k.handler; delete k.handler; }
            }
            if (!p.cutscenes.some((c) => c.id === id)) p.cutscenes.push(cut);
        }
    };

    // ── checks ─────────────────────────────────────────────────────────────────
    const placeIds = (s) => s.places.concat(...s.facings.map((f) => f.places)).map((x) => x.id);
    const layerIds = (s) => F.allLayers(s.layers).concat(...s.facings.map((f) => F.allLayers(f.layers))).map((l) => l.id).concat(["backdrop", "places"]);
    // The problems of a cutscene: [{ level, text, track, key }]. ctx: { files, project, lineIds (a Set or null) }.
    C.problems = function (cut, ctx) {
        const out = [];
        const p = ctx.project, files = ctx.files || {};
        const add = (level, text, track, key) => out.push({ level, text, track: track ? track.id : null, key: key == null ? null : key });
        const hasFile = (path) => Object.keys(files).some((f) => f.toLowerCase() === String(path).toLowerCase());
        const isSprite = (name) => p.game.sprites.some((x) => x.name === name);
        const picture = (name, tr, ki, what) => {
            if (!name) return;
            if (isSprite(name)) return;
            if (!F.PICTURE_EXT.test(name)) add("error", what + " " + name + " is not a PNG or a sprite.", tr, ki);
            else if (!hasFile(name)) add("warning", what + " " + name + " is missing.", tr, ki);
        };
        const sound = (name, tr, ki) => {
            if (!name) return;
            if (!F.SOUND_EXT.test(name)) add("error", "The sound " + name + " is not Ogg Vorbis or WAVE.", tr, ki);
            else if (!hasFile(name)) add("warning", "The sound " + name + " is missing.", tr, ki);
        };
        const ids = new Set();
        const len = C.length(cut);
        if (!cut.tracks.length) add("warning", "The cutscene " + cut.id + " has no tracks.");
        if (cut.under === "backdrop") picture(cut.backdrop, null, null, "The backdrop");
        if (cut.under === "backdrop" && !cut.backdrop) add("warning", "The cutscene " + cut.id + " is over a backdrop, but names none.");
        if (cut.enter && !p.scenes.some((s) => s.id === cut.enter)) add("error", "The cutscene " + cut.id + " plays on entering an unknown scene '" + cut.enter + "'.");
        if (cut.tracks.filter((t) => t.kind === "camera").length > 1) add("warning", "The cutscene " + cut.id + " has more than one camera track: the first is used.");
        for (const tr of cut.tracks) {
            if (!tr.id) add("error", "A track has no id.", tr);
            else if (ids.has(tr.id)) add("error", "Two tracks share the id '" + tr.id + "'.", tr);
            ids.add(tr.id);
            if (!C.KINDS[tr.kind]) { add("error", "Unknown track kind '" + tr.kind + "'.", tr); continue; }
            if (!tr.keys.length) add("note", "The track " + tr.id + " has no keys.", tr);
            if (tr.kind === "picture") picture(tr.picture, tr, null, "The picture");
            if (tr.kind === "picture" && !tr.picture && !tr.keys.some((k) => k.picture)) add("warning", "The picture track " + tr.id + " shows no picture.", tr);
            if (tr.kind === "film") { if (!tr.film) add("warning", "The film track " + tr.id + " names no film (a sprite sheet).", tr); else if (!isSprite(tr.film)) picture(tr.film, tr, null, "The film"); sound(tr.sound, tr, null); }
            if (tr.kind === "sound") sound(tr.sound, tr, null);
            if (tr.kind === "view" && cut.under === "scene" && cut.enter && !p.scenes.some((s) => s.id === cut.enter && s.panorama)) add("warning", "The view track " + tr.id + " turns a panorama, but the scene it plays on entering (" + cut.enter + ") is not one.", tr);
            if (tr.kind === "view" && cut.under !== "scene") add("warning", "The view track " + tr.id + " turns the scene's panorama, but the cutscene is not shown over the scene.", tr);
            if (tr.kind === "place") {
                const [sid, pid] = String(tr.place || "").includes("/") ? String(tr.place).split("/") : [cut.enter || "", tr.place];
                if (!pid) add("error", "The place track " + tr.id + " names no click place.", tr);
                else {
                    const scenes = sid ? p.scenes.filter((s) => s.id === sid) : p.scenes;
                    if (!scenes.some((s) => placeIds(s).includes(pid))) add("error", "The place track " + tr.id + " names an unknown click place '" + tr.place + "'.", tr);
                }
            }
            if (tr.kind === "layer") {
                if (!tr.layer) add("error", "The layer track " + tr.id + " names no layer.", tr);
                else {
                    const owners = tr.owner ? p.scenes.filter((s) => s.id === tr.owner) : p.scenes;
                    if (tr.owner && !owners.length) add("error", "The layer track " + tr.id + " names an unknown scene '" + tr.owner + "'.", tr);
                    else if (!owners.some((s) => layerIds(s).includes(tr.layer))) add("error", "The layer track " + tr.id + " names an unknown layer '" + tr.layer + "'.", tr);
                }
            }
            const keys = C.sortedKeys(tr);
            keys.forEach((k, i) => {
                const ki = tr.keys.indexOf(k);
                const at = Number(k.at) || 0;
                if (!(at >= 0)) add("error", "A key of " + tr.id + " has no time.", tr, ki);
                if (num(cut.length) != null && at > len) add("warning", "A key of " + tr.id + " is at " + at + " ms, after the cutscene's end (" + len + " ms).", tr, ki);
                if (tr.kind === "picture" && k.picture) picture(k.picture, tr, ki, "The picture");
                if (tr.kind === "sound" && k.sound) sound(k.sound, tr, ki);
                if (tr.kind === "music" && k.music) sound(k.music, tr, ki);
                if (tr.kind === "caption") {
                    if (!k.text && !k.line) add("error", "A caption of " + tr.id + " has neither words nor a line.", tr, ki);
                    if (k.line && ctx.lineIds && !ctx.lineIds.has(k.line)) add("error", "A caption of " + tr.id + " names an unknown line '" + k.line + "'.", tr, ki);
                    const who = k.who || tr.who;
                    if (who && who !== "player" && who !== "narrator" && !p.characters.some((c) => c.id === who) && !ctx.mentioned.has(who)) add("warning", "A caption of " + tr.id + " is said by an unknown character '" + who + "'.", tr, ki);
                }
                if (tr.kind === "steps" && !arr(k.steps).length && !k.handler_name) add("note", "A steps key of " + tr.id + " has no steps.", tr, ki);
                if (tr.kind === "flags" && !arr(k.set).some((f) => f.name)) add("note", "A flags key of " + tr.id + " sets nothing.", tr, ki);
                if (k.path && arr(k.path).length % 2) add("error", "A key of " + tr.id + " has a path with an odd count of numbers.", tr, ki);
                if (k.ease && !C.EASINGS.includes(k.ease) && !(Array.isArray(k.ease) && k.ease.length === 4)) add("error", "A key of " + tr.id + " has an unknown easing '" + k.ease + "'.", tr, ki);
                // (Keys that overlap: two at the same time setting the same thing, or one starting before the last has ended.)
                const next = keys[i + 1];
                if (next) {
                    const nat = Number(next.at) || 0;
                    if (nat === at) {
                        const both = C.KINDS[tr.kind].keys.filter((n) => has(k, n) && has(next, n));
                        if (both.length || !C.isMoving(tr.kind)) add("warning", "Two keys of " + tr.id + " are both at " + at + " ms" + (both.length ? " (" + both.join(", ") + ")" : "") + ".", tr, ki);
                    } else {
                        const span = C.keySpan(tr, k);
                        if (span > 0 && at + span > nat && (tr.kind === "caption" || tr.kind === "layer")) add("warning", "A key of " + tr.id + " at " + at + " ms lasts until " + (at + span) + " ms, past the next key at " + nat + " ms.", tr, ki);
                    }
                }
            });
        }
        // (Captions on different tracks said at the same time: only one caption shows at a time.)
        const spans = [];
        for (const tr of cut.tracks) if (tr.kind === "caption") for (const k of tr.keys) spans.push([Number(k.at) || 0, (Number(k.at) || 0) + C.keySpan(tr, k), tr]);
        spans.sort((a, b) => a[0] - b[0]);
        for (let i = 1; i < spans.length; i++) if (spans[i][2] !== spans[i - 1][2] && spans[i][0] < spans[i - 1][1]) add("note", "Captions of " + spans[i - 1][2].id + " and " + spans[i][2].id + " overlap: the later waits for the earlier.", spans[i][2]);
        return out;
    };

    // ── steps and conditions ───────────────────────────────────────────────────
    Object.assign(F.STEPS, {
        cutscene: { label: "Play cutscene", fields: ["cutscene"] },
        skip_cutscene: { label: "Skip the cutscene", fields: [] },
    });
    Object.assign(F.TERMS, {
        cutscene_seen: { label: "Cutscene seen", fields: ["cutscene", "is"] },
    });
    const yes = (t) => t.is !== false && t.is !== "false";

    const X = {};
    X.normalize = function (out, raw) { out.cutscenes = arr(raw.cutscenes).map(C.normalizeCutscene); };
    X.walk = function (p, fn, cfn) {
        for (const cut of p.cutscenes) {
            const w = { kind: "cutscene", id: cut.id };
            cfn(cut.when, Object.assign({ part: "plays when" }, w));
            fn(cut.then, Object.assign({ part: "after it" }, w));
            for (const tr of cut.tracks) if (tr.kind === "steps") tr.keys.forEach((k) => fn(arr(k.steps), Object.assign({ part: "track " + tr.id + " at " + (Number(k.at) || 0) + " ms" }, w)));
        }
    };
    X.stepLines = function (p, s) {
        if (s.kind === "cutscene") return ["neo.cutscene.play(" + L(s.cutscene) + ")"];
        if (s.kind === "skip_cutscene") return ["neo.cutscene.skip()"];
        return null;
    };
    X.termLua = function (t) {
        if (t.kind === "cutscene_seen") return "neo.cutscene.seen(" + L(t.cutscene) + ")" + (yes(t) ? " > 0" : " == 0");
        return null;
    };
    X.compileLua = C.compileLua;
    X.compileManifest = C.compileManifest;
    X.adopt = C.adopt;
    X.validate = function (p, files, add) {
        const lua = Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)).map((f) => F.text(files[f])).join("\n");
        const mentioned = new Set(NeoLua.strings(lua));
        let lineIds = null;
        for (const x of F.extensions) if (x.lineIds) { const l = x.lineIds(p); if (l) { lineIds = lineIds || new Set(); for (const id of l) lineIds.add(id); } }
        const seen = new Set();
        const played = new Set();
        F.walk(p, (steps) => { for (const s of steps) if (s.kind === "cutscene" && s.cutscene) played.add(s.cutscene); });
        for (const cut of p.cutscenes) {
            const w = { kind: "cutscene", id: cut.id };
            if (!cut.id) { add("error", "A cutscene has no id.", w); continue; }
            if (!/^[A-Za-z0-9_.-]+$/.test(cut.id)) add("error", "The cutscene id '" + cut.id + "' has letters other than A-Z, 0-9, _ . -", w);
            if (seen.has(cut.id)) add("error", "Two cutscenes share the id '" + cut.id + "'.", w);
            seen.add(cut.id);
            for (const pr of C.problems(cut, { project: p, files, lineIds, mentioned })) add(pr.level, "Cutscene " + cut.id + ": " + pr.text, Object.assign({ track: pr.track, key: pr.key }, w));
            if (!cut.enter && !played.has(cut.id) && !mentioned.has(cut.id)) add("warning", "The cutscene " + cut.id + " is never played (no step plays it, and it plays on entering no scene).", w);
        }
        F.walk(p, (steps, where) => {
            for (const s of steps) if (s.kind === "cutscene") {
                if (!s.cutscene) add("error", "A Play cutscene step names no cutscene (" + F.whereText(where) + ").", where);
                else if (!seen.has(s.cutscene) && !mentioned.has(s.cutscene)) add("error", "Unknown cutscene '" + s.cutscene + "' (" + F.whereText(where) + ").", where);
            }
        }, (c, where) => {
            for (const t of c.terms) if (t.kind === "cutscene_seen" && t.cutscene && !seen.has(t.cutscene) && !mentioned.has(t.cutscene)) add("error", "Unknown cutscene '" + t.cutscene + "' (" + F.whereText(where) + ").", where);
        });
    };
    X.reach = function (p, follow) {
        for (const cut of p.cutscenes) { follow(cut.then); for (const tr of cut.tracks) if (tr.kind === "steps") for (const k of tr.keys) follow(arr(k.steps)); }
    };
    X.words = (p) => p.cutscenes.map((c) => c.id);
    X.lists = (p) => ({
        "dl-cutscenes": p.cutscenes.map((c) => c.id),
        "dl-place-paths": [].concat(...p.scenes.map((s) => placeIds(s).map((id) => s.id + "/" + id))),
        "dl-sprites": p.game.sprites.map((x) => x.name),
    });

    // ── the progression chart ──────────────────────────────────────────────────
    // A cutscene is a box: a Play cutscene step leads to it, entering its scene leads to it (gated by its
    // condition), and what its flags and steps keys and its After steps do is put on it.
    X.termFact = (t) => (t.kind === "cutscene_seen" && t.cutscene ? "cutscene:" + t.cutscene : null);
    X.progressStep = function (s, owner, api) {
        if (s.kind === "cutscene" && s.cutscene) api.edge(owner, "cutscene:" + s.cutscene, "leads");
    };
    X.progressGraph = function (p, files, api) {
        for (const cut of p.cutscenes) {
            if (!cut.id) continue;
            const b = api.box("cutscene:" + cut.id, "cutscene", cut.title || cut.id, { kind: "cutscene", id: cut.id }, "cutscene");
            api.produce(b.id, "cutscene:" + cut.id);
            if (cut.enter) { api.edge("scene:" + cut.enter, b.id, "leads"); if (cut.when && cut.when.terms.length) api.gate(b.id, cut.when); }
            for (const tr of cut.tracks) {
                if (tr.kind === "flags") for (const k of tr.keys) for (const f of arr(k.set)) if (f.name && f.value !== false && f.value !== "false") api.produce(b.id, "flag:" + f.name);
                if (tr.kind === "steps") for (const k of tr.keys) api.effects(arr(k.steps), b.id);
            }
            api.effects(cut.then, b.id);
        }
    };

    // ── the step and condition fields (forms.js) ───────────────────────────────
    X.stepFields = function (s, f) {
        if (s.kind === "cutscene") return [f.text(s, "cutscene", { list: "dl-cutscenes", placeholder: "cutscene" })];
        if (s.kind === "skip_cutscene") return [f.h("span.hint", { text: "ends the cutscene playing, as its Skip does" })];
        return null;
    };
    X.termFields = function (t, f) {
        if (t.kind === "cutscene_seen") return [f.text(t, "cutscene", { list: "dl-cutscenes", placeholder: "cutscene" }), f.choice(t, "is", [["true", "has been seen"], ["false", "has not been seen"]], { bool: true })];
        return null;
    };
    X.tree = function (p, section) {
        section("cutscenes", "Cutscenes", p.cutscenes.map((c) => ({ kind: "cutscene", id: c.id, label: c.title ? c.title + " (" + c.id + ")" : c.id,
            badge: (c.enter ? "on " + c.enter + " " : "") + Math.round(C.length(c) / 100) / 10 + " s" })),
        { add: () => root.NeoCutsceneEditor && root.NeoCutsceneEditor.add() });
    };

    F.extend(X);
    root.NeoCutscenes = C;
    if (typeof module !== "undefined" && module.exports) module.exports = C;
})(typeof self !== "undefined" ? self : globalThis);
