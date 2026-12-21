// Part of the Krolmeister Project (2019-2026).
// Panoramas and 3D models in the project (docs/spec/neo-package-format.md, "Panoramas" and "Models"): the data,
// the Lua they compile to, the steps they add, their checks, and what the pages that edit them share: the view's
// math (the same as the engine's), a panorama's kind from its picture, models read from OBJ (with MTL), glTF and
// GLB, and the drawing of both in software. The pages are js/panorama-editor.js and js/model-page.js.
//
// In neo-project.json:
//   scene.panorama: { picture, faces: { front, right, back, left, up, down }, kind ("" for by its shape), fov,
//                     zoom_min, zoom_max, pitch_min, pitch_max, yaw_min, yaw_max, heading, start_yaw, start_pitch,
//                     step, turn_ms, drag, keys, edges, edge_pan, keep_view }        (null: a flat scene)
//   facing.yaw, facing.pitch                                    (a panorama scene's facings: their directions)
//   place.at: [yaw, pitch, w, h] | null; place.dirs: [yaw, pitch, ...] | null; place.screen: true (on the screen)
//   layer.at: [yaw, pitch, w, h] | null                         (a layer laid on the sphere)
//   scene.model, item.inspect: { file, start_yaw, start_pitch, zoom, zoom_min, zoom_max, axes, drag_speed, key_step,
//                     rect, parts: [{ name, hidden, shown_when, tint }],
//                     regions: [{ id, label, part, at: [x, y, z] | null, radius, face: [x, y, z] | null, look,
//                                 when, click: [steps], pointer }] }               (null: none)
//   game.model_triangles: the most triangles a model should have (20000 when not given)
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const L = F.luaString;
    const S = {};

    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});
    const cond = (v) => (v && Array.isArray(v.terms) ? { any: !!v.any, terms: v.terms } : F.newCondition());
    const numOr = (v, d) => (v === "" || v == null || !Number.isFinite(Number(v)) ? d : Number(v));
    const num = (v) => (v === "" || v == null || !Number.isFinite(Number(v)) ? null : String(Number(v)));
    const nums = (xs) => "{ " + xs.map((v) => String(numOr(v, 0))).join(", ") + " }";
    S.DEFAULT_TRIANGLES = 20000;
    S.KINDS = ["sphere", "cylinder", "cube"];
    S.FACES = ["front", "right", "back", "left", "up", "down"];
    S.MODEL_EXT = /\.(obj|gltf|glb)$/i;

    // ── the view's math (runtime/56_panoramas_and_models.lua and panoramas.cpp see the same) ──────────────────────
    S.wrap = (a) => ((a + 180) % 360 + 360) % 360 - 180;
    S.camera = function (v) {
        const r = Math.PI / 180;
        const cp = Math.cos(v.pitch * r), sp = Math.sin(v.pitch * r), ct = Math.cos(v.yaw * r), st = Math.sin(v.yaw * r);
        return { cx: v.x + v.w / 2, cy: v.y + v.h / 2, f: (v.w / 2) / Math.tan(Math.max(1, Math.min(170, v.fov)) * r / 2),
            m: [ct, -st * sp, st * cp, 0, cp, sp, -st, -ct * sp, ct * cp] };
    };
    function dir(yaw, pitch) {
        const r = Math.PI / 180, cp = Math.cos(pitch * r);
        return [Math.sin(yaw * r) * cp, Math.sin(pitch * r), Math.cos(yaw * r) * cp];
    }
    function inCamera(c, yaw, pitch) {
        const d = dir(yaw, pitch), m = c.m;
        return [m[0] * d[0] + m[3] * d[1] + m[6] * d[2], m[1] * d[0] + m[4] * d[1] + m[7] * d[2], m[2] * d[0] + m[5] * d[1] + m[8] * d[2]];
    }
    S.project = function (c, yaw, pitch) {
        const s = inCamera(c, yaw, pitch);
        if (s[2] <= 1e-6) return null;
        return [c.cx + c.f * s[0] / s[2], c.cy - c.f * s[1] / s[2]];
    };
    S.ray = function (c, px, py) {
        const sx = px - c.cx, sy = c.cy - py, m = c.m;
        return [m[0] * sx + m[1] * sy + m[2] * c.f, m[3] * sx + m[4] * sy + m[5] * c.f, m[6] * sx + m[7] * sy + m[8] * c.f];
    };
    S.unproject = function (c, px, py) {
        const d = S.ray(c, px, py);
        return [Math.atan2(d[0], d[2]) * 180 / Math.PI, Math.atan2(d[1], Math.hypot(d[0], d[2])) * 180 / Math.PI];
    };
    // A polygon of directions [yaw, pitch, ...] as the screen shows it, its edges followed in steps of 3 degrees and
    // cut where it goes behind the view; null when nothing of it is in front.
    S.outline = function (c, dirs) {
        const n = dirs.length / 2;
        if (n < 2) return null;
        const pts = [];
        for (let i = 0; i < n; i++) {
            const ay = dirs[i * 2], ap = dirs[i * 2 + 1];
            const j = (i + 1) % n;
            const by = ay + S.wrap(dirs[j * 2] - ay), bp = dirs[j * 2 + 1];
            const steps = Math.max(1, Math.ceil(Math.max(Math.abs(by - ay), Math.abs(bp - ap)) / 3));
            for (let s = 0; s < steps; s++) pts.push(inCamera(c, ay + (by - ay) * s / steps, ap + (bp - ap) * s / steps));
        }
        const near = 0.02, out = [];
        for (let i = 0; i < pts.length; i++) {
            const a = pts[i], b = pts[(i + 1) % pts.length];
            const ain = a[2] > near, bin = b[2] > near;
            if (ain) out.push(a);
            if (ain !== bin) { const k = (near - a[2]) / (b[2] - a[2]); out.push([a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, near]); }
        }
        if (out.length < 3) return null;
        const poly = [];
        for (const p of out) poly.push(c.cx + c.f * p[0] / p[2], c.cy - c.f * p[1] / p[2]);
        return poly;
    };
    // A place's directions: its `at` box or its `dirs`; on a facing (fv = { yaw, pitch, fov }), its rectangle or
    // polygon where the facing looks (area: the scene's part, [w, h]).
    S.placeDirs = function (pl, fv, area) {
        if (pl.screen) return null;
        if (Array.isArray(pl.at) && pl.at.length >= 4) {
            const [y, p, w, h] = pl.at.map(Number);
            return [y - w / 2, p + h / 2, y + w / 2, p + h / 2, y + w / 2, p - h / 2, y - w / 2, p - h / 2];
        }
        if (Array.isArray(pl.dirs) && pl.dirs.length >= 6) return pl.dirs.map(Number);
        if (!fv) return null;
        const c = S.camera({ yaw: fv.yaw, pitch: fv.pitch, fov: fv.fov, x: 0, y: 0, w: area[0], h: area[1] });
        const pts = pl.poly && pl.poly.length >= 6 ? pl.poly : (() => { const [x, y, w, h] = pl.rect || [0, 0, 0, 0]; return [x, y, x + w, y, x + w, y + h, x, y + h]; })();
        const out = [];
        const n = pts.length / 2;
        for (let i = 0; i < n; i++) {
            const ax = pts[i * 2], ay = pts[i * 2 + 1], bx = pts[((i + 1) % n) * 2], by = pts[((i + 1) % n) * 2 + 1];
            for (let s = 0; s < 6; s++) out.push(...S.unproject(c, ax + (bx - ax) * s / 6, ay + (by - ay) * s / 6));
        }
        return out;
    };
    // A box of directions [yaw, pitch, w, h] around a list of directions (yaws taken near the first).
    S.dirBox = function (dirs) {
        const y0 = dirs[0];
        let lo = Infinity, hi = -Infinity, plo = Infinity, phi = -Infinity;
        for (let i = 0; i < dirs.length; i += 2) {
            const y = y0 + S.wrap(dirs[i] - y0);
            lo = Math.min(lo, y); hi = Math.max(hi, y); plo = Math.min(plo, dirs[i + 1]); phi = Math.max(phi, dirs[i + 1]);
        }
        return [S.wrap((lo + hi) / 2), (plo + phi) / 2, hi - lo, phi - plo];
    };

    // ── pictures ──────────────────────────────────────────────────────────────
    // A PNG's size from its bytes: [w, h], or null when it is not a PNG.
    S.pngSize = function (bytes) {
        if (!bytes || bytes.length < 24 || bytes[0] !== 0x89 || bytes[1] !== 0x50 || bytes[2] !== 0x4E || bytes[3] !== 0x47) return null;
        const at = (i) => ((bytes[i] << 24) | (bytes[i + 1] << 16) | (bytes[i + 2] << 8) | bytes[i + 3]) >>> 0;
        return [at(16), at(20)];
    };
    const fileOf = (files, path) => {
        if (!path) return null;
        if (files[path]) return files[path];
        const k = Object.keys(files || {}).find((f) => f.toLowerCase() === String(path).toLowerCase());
        return k ? files[k] : null;
    };
    S.fileOf = fileOf;
    // A panorama's kind and what is wrong with its pictures: { kind, size, faces, problems: [[level, text]] }.
    S.panoramaKind = function (pano, files) {
        const out = { kind: pano.kind || "", size: null, problems: [] };
        const hasFaces = pano.faces && S.FACES.some((f) => pano.faces[f]);
        if (hasFaces && !pano.picture) {
            out.kind = "cube";
            let side = null;
            for (const f of S.FACES) {
                const name = pano.faces[f];
                if (!name) { out.problems.push(["error", "The cube's " + f + " face has no picture."]); continue; }
                const b = fileOf(files, name);
                if (!b) { out.problems.push(["error", "The cube's " + f + " face " + name + " is missing."]); continue; }
                const sz = S.pngSize(b);
                if (!sz) { out.problems.push(["error", "The cube's " + f + " face " + name + " is not a PNG."]); continue; }
                if (sz[0] !== sz[1]) out.problems.push(["error", "The cube's " + f + " face " + name + " is " + sz[0] + "x" + sz[1] + ": a face must be square."]);
                if (side && (sz[0] !== side[0])) out.problems.push(["warning", "The cube's faces differ in size (" + f + " is " + sz[0] + ", others " + side[0] + ")."]);
                side = side || sz;
            }
            out.size = side;
            return out;
        }
        if (!pano.picture) { out.kind = out.kind || "sketch"; return out; }
        const b = fileOf(files, pano.picture);
        if (!b) { out.problems.push(["error", "The panorama's picture " + pano.picture + " is missing."]); return out; }
        const sz = S.pngSize(b);
        if (!sz) { out.problems.push(["error", "The panorama's picture " + pano.picture + " is not a PNG."]); return out; }
        out.size = sz;
        const [w, h] = sz;
        if (!out.kind) out.kind = w === h * 6 ? "cube" : (Math.abs(w - 2 * h) <= 2 ? "sphere" : "cylinder");
        const ranged = numOr(pano.yaw_min, null) != null && numOr(pano.yaw_max, null) != null;
        if (out.kind === "sphere" && Math.abs(w - 2 * h) > 2 && !ranged) out.problems.push(["warning", "A sphere's picture is twice as wide as it is high; " + pano.picture + " is " + w + "x" + h + " (it will look stretched)."]);
        if (out.kind === "cube" && w !== h * 6) out.problems.push(["error", "A cube in one picture is six square faces side by side (six times as wide as high); " + pano.picture + " is " + w + "x" + h + "."]);
        if (out.kind === "cylinder") {
            const span = ranged ? numOr(pano.yaw_max, 180) - numOr(pano.yaw_min, -180) : 360;
            const top = Math.atan((h / 2) / (w / (span * Math.PI / 180))) * 180 / Math.PI;
            if (top < 15) out.problems.push(["warning", "The cylinder " + pano.picture + " (" + w + "x" + h + ") shows only " + Math.round(top) + " degrees up and down: the view can hardly tilt, and a wide view shows past its edges."]);
            if (h > w) out.problems.push(["warning", "The cylinder " + pano.picture + " is taller than it is wide: a strip that goes round is wide."]);
        }
        if (w > 8192 || h > 8192) out.problems.push(["warning", "The panorama " + pano.picture + " is " + w + "x" + h + ": pictures over 8192 points a side are slow on phones."]);
        return out;
    };

    // ── models: read ──────────────────────────────────────────────────────────
    const dec = typeof TextDecoder !== "undefined" ? new TextDecoder() : null;
    const textOf = (b) => (dec ? dec.decode(b) : Buffer.from(b).toString("utf8"));
    const folderOf = (p) => { const i = String(p).lastIndexOf("/"); return i < 0 ? "" : p.slice(0, i + 1); };
    function joined(folder, name) {
        const out = [];
        for (const part of (folder + String(name).replace(/\\/g, "/")).split("/")) {
            if (!part || part === ".") continue;
            if (part === "..") out.pop(); else out.push(part);
        }
        return out.join("/");
    }
    function base64(s) {
        if (typeof atob === "function") { const t = atob(s); const out = new Uint8Array(t.length); for (let i = 0; i < t.length; i++) out[i] = t.charCodeAt(i); return out; }
        return new Uint8Array(Buffer.from(s, "base64"));
    }
    // A model: { pos: [x, y, z, ...], uv, nor, tris: [{ v: [a, b, c], part, mat }], parts: [names],
    // mats: [{ name, color: [r, g, b, a], texture, image (bytes of its PNG) }], missing: [files], error }.
    S.readModel = function (path, files) {
        const m = { pos: [], uv: [], nor: [], tris: [], parts: [], mats: [], missing: [], error: "" };
        const bytes = fileOf(files, path);
        if (!bytes) { m.error = "there is no such file"; return m; }
        const part = (name) => { let i = m.parts.indexOf(name); if (i < 0) { m.parts.push(name); i = m.parts.length - 1; } return i; };
        try {
            if (/\.obj$/i.test(path)) readObj(m, path, bytes, files, part);
            else if (/\.(gltf|glb)$/i.test(path)) readGltf(m, path, bytes, files, part);
            else m.error = "it is not an OBJ, glTF or GLB file";
        } catch (e) { m.error = String(e.message || e); }
        for (const mat of m.mats) {
            if (mat.image || !mat.texture || /^image /.test(mat.texture)) continue;
            const b = fileOf(files, mat.texture);
            if (b && S.pngSize(b)) mat.image = b; else m.missing.push(mat.texture + (b ? " (not a PNG)" : ""));
        }
        if (!m.error && !m.tris.length) m.error = "it holds no triangles";
        return m;
    };
    function readObj(m, path, bytes, files, part) {
        const folder = folderOf(path);
        const P = [], T = [], N = [], made = new Map(), mats = new Map();
        let mat = -1, pt = -1;
        const mtl = (file) => {
            const b = fileOf(files, file);
            if (!b) { m.missing.push(file); return; }
            let at = -1;
            for (const raw of textOf(b).split(/\r?\n/)) {
                const w = raw.trim().split(/\s+/);
                if (w[0] === "newmtl") { m.mats.push({ name: raw.trim().slice(7).trim(), color: [1, 1, 1, 1], texture: "" }); at = m.mats.length - 1; mats.set(m.mats[at].name, at); }
                else if (at < 0) continue;
                else if (w[0] === "Kd") m.mats[at].color = [Number(w[1]), Number(w[2]), Number(w[3]), m.mats[at].color[3]];
                else if (w[0] === "d") m.mats[at].color[3] = Number(w[1]);
                else if (w[0] === "Tr") m.mats[at].color[3] = 1 - Number(w[1]);
                else if (w[0] === "map_Kd") m.mats[at].texture = joined(folderOf(file), w[w.length - 1]);
            }
        };
        for (const raw of textOf(bytes).split(/\r?\n/)) {
            const line = raw.trim();
            if (!line || line[0] === "#") continue;
            const w = line.split(/\s+/);
            if (w[0] === "v") P.push([+w[1], +w[2], +w[3]]);
            else if (w[0] === "vt") T.push([+w[1], +w[2]]);
            else if (w[0] === "vn") N.push([+w[1], +w[2], +w[3]]);
            else if (w[0] === "o" || w[0] === "g") pt = part(line.slice(2).trim() || "model");
            else if (w[0] === "usemtl") { const name = line.slice(6).trim(); if (!mats.has(name)) { m.mats.push({ name, color: [1, 1, 1, 1], texture: "" }); mats.set(name, m.mats.length - 1); } mat = mats.get(name); }
            else if (w[0] === "mtllib") for (const f of w.slice(1)) mtl(joined(folder, f));
            else if (w[0] === "f") {
                const corners = [];
                for (const c of w.slice(1)) {
                    const idx = c.split("/").map((x) => (x === "" ? 0 : parseInt(x, 10)));
                    const counts = [P.length, T.length, N.length];
                    for (let k = 0; k < 3; k++) { if (idx[k] < 0) idx[k] = counts[k] + idx[k] + 1; if (!(idx[k] > 0 && idx[k] <= counts[k])) idx[k] = 0; }
                    if (!idx[0]) continue;
                    const key = idx[0] + "/" + idx[1] + "/" + idx[2];
                    if (!made.has(key)) {
                        const v = m.pos.length / 3;
                        m.pos.push(...P[idx[0] - 1]);
                        m.uv.push(idx[1] ? T[idx[1] - 1][0] : 0, idx[1] ? 1 - T[idx[1] - 1][1] : 0);
                        m.nor.push(...(idx[2] ? N[idx[2] - 1] : [0, 0, 0]));
                        made.set(key, v);
                    }
                    corners.push(made.get(key));
                }
                if (pt < 0) pt = part("model");
                for (let k = 1; k + 1 < corners.length; k++) m.tris.push({ v: [corners[0], corners[k], corners[k + 1]], part: pt, mat });
            }
        }
    }
    function readGltf(m, path, bytes, files, part) {
        const folder = folderOf(path);
        let doc, bin = null;
        if (bytes.length >= 12 && bytes[0] === 0x67 && bytes[1] === 0x6C && bytes[2] === 0x54 && bytes[3] === 0x46) {
            const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
            let at = 12;
            while (at + 8 <= bytes.length) {
                const len = dv.getUint32(at, true), kind = dv.getUint32(at + 4, true);
                const body = bytes.subarray(at + 8, at + 8 + len);
                if (kind === 0x4E4F534A) doc = JSON.parse(textOf(body)); else if (kind === 0x004E4942) bin = body;
                at += 8 + len;
            }
        } else doc = JSON.parse(textOf(bytes));
        if (!doc) throw new Error("it holds no glTF document");
        const uriBytes = (uri) => {
            if (/^data:/.test(uri)) return base64(uri.slice(uri.indexOf(",") + 1));
            return fileOf(files, joined(folder, decodeURIComponent(uri)));
        };
        const buffers = arr(doc.buffers).map((b, i) => {
            if (!b.uri && i === 0 && bin) return bin;
            const got = b.uri ? uriBytes(b.uri) : null;
            if (!got) m.missing.push(joined(folder, b.uri || ""));
            return got || new Uint8Array(0);
        });
        const view = (i) => { const v = doc.bufferViews[i]; const b = buffers[v.buffer]; return { b, off: (v.byteOffset || 0) + b.byteOffset, len: v.byteLength, stride: v.byteStride || 0 }; };
        const acc = (i, comps) => {
            const a = doc.accessors[i];
            const v = view(a.bufferView);
            const size = { 5126: 4, 5125: 4, 5123: 2, 5122: 2, 5121: 1, 5120: 1 }[a.componentType || 5126];
            const have = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type] || 1;
            const stride = v.stride || size * have;
            const dv = new DataView(v.b.buffer, v.off + (a.byteOffset || 0));
            const out = [];
            for (let k = 0; k < a.count; k++) for (let c = 0; c < comps; c++) {
                if (c >= have) { out.push(0); continue; }
                const o = k * stride + c * size;
                const t = a.componentType || 5126;
                let x = t === 5126 ? dv.getFloat32(o, true) : t === 5125 ? dv.getUint32(o, true) : t === 5123 ? dv.getUint16(o, true) : t === 5122 ? dv.getInt16(o, true) : t === 5121 ? dv.getUint8(o) : dv.getInt8(o);
                if (a.normalized) x = t === 5123 ? x / 65535 : t === 5121 ? x / 255 : t === 5122 ? Math.max(-1, x / 32767) : t === 5120 ? Math.max(-1, x / 127) : x;
                out.push(x);
            }
            return out;
        };
        const matIndex = new Map();
        const material = (i) => {
            if (i == null) return -1;
            if (matIndex.has(i)) return matIndex.get(i);
            const md = doc.materials[i] || {};
            const pbr = md.pbrMetallicRoughness || {};
            const out = { name: md.name || "material " + i, color: (pbr.baseColorFactor || [1, 1, 1, 1]).slice(), texture: "" };
            if (pbr.baseColorTexture) {
                const tx = (doc.textures || [])[pbr.baseColorTexture.index] || {};
                const img = (doc.images || [])[tx.source] || {};
                if (img.uri) { out.texture = /^data:/.test(img.uri) ? "image " + tx.source : joined(folder, decodeURIComponent(img.uri)); if (/^data:/.test(img.uri)) out.image = base64(img.uri.slice(img.uri.indexOf(",") + 1)); }
                else if (img.bufferView != null) { const v = view(img.bufferView); out.texture = "image " + tx.source; out.image = new Uint8Array(v.b.buffer, v.off, v.len); }
                if (out.image && !S.pngSize(out.image)) { m.missing.push(out.texture + " (not a PNG)"); out.image = null; }
            }
            m.mats.push(out);
            matIndex.set(i, m.mats.length - 1);
            return m.mats.length - 1;
        };
        const mul = (a, b) => { const r = new Array(16).fill(0); for (let c = 0; c < 4; c++) for (let rr = 0; rr < 4; rr++) for (let k = 0; k < 4; k++) r[c * 4 + rr] += a[k * 4 + rr] * b[c * 4 + k]; return r; };
        const local = (n) => {
            if (n.matrix) return n.matrix.slice();
            const [tx, ty, tz] = n.translation || [0, 0, 0], [qx, qy, qz, qw] = n.rotation || [0, 0, 0, 1], [sx, sy, sz] = n.scale || [1, 1, 1];
            const rot = [1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy + qz * qw), 2 * (qx * qz - qy * qw), 2 * (qx * qy - qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz + qx * qw),
                2 * (qx * qz + qy * qw), 2 * (qy * qz - qx * qw), 1 - 2 * (qx * qx + qy * qy)];
            const k = [sx, sy, sz];
            const out = new Array(16).fill(0);
            for (let c = 0; c < 3; c++) for (let r = 0; r < 3; r++) out[c * 4 + r] = rot[c * 3 + r] * k[c];
            out[12] = tx; out[13] = ty; out[14] = tz; out[15] = 1;
            return out;
        };
        const visit = (i, parent, depth) => {
            const n = (doc.nodes || [])[i];
            if (!n || depth > 64) return;
            const mat = mul(parent, local(n));
            if (n.mesh != null) {
                const mesh = doc.meshes[n.mesh];
                const pt = part(n.name || mesh.name || "mesh " + n.mesh);
                for (const prim of mesh.primitives || []) {
                    if ((prim.mode == null ? 4 : prim.mode) !== 4 || prim.attributes.POSITION == null) continue;
                    const P = acc(prim.attributes.POSITION, 3);
                    const N = prim.attributes.NORMAL != null ? acc(prim.attributes.NORMAL, 3) : null;
                    const T = prim.attributes.TEXCOORD_0 != null ? acc(prim.attributes.TEXCOORD_0, 2) : null;
                    const base = m.pos.length / 3, count = P.length / 3;
                    for (let k = 0; k < count; k++) {
                        const [x, y, z] = [P[k * 3], P[k * 3 + 1], P[k * 3 + 2]];
                        for (let r = 0; r < 3; r++) m.pos.push(mat[r] * x + mat[4 + r] * y + mat[8 + r] * z + mat[12 + r]);
                        if (N) { const n3 = [0, 1, 2].map((r) => mat[r] * N[k * 3] + mat[4 + r] * N[k * 3 + 1] + mat[8 + r] * N[k * 3 + 2]); const l = Math.hypot(...n3) || 1; m.nor.push(n3[0] / l, n3[1] / l, n3[2] / l); }
                        else m.nor.push(0, 0, 0);
                        m.uv.push(T ? T[k * 2] : 0, T ? T[k * 2 + 1] : 0);
                    }
                    const mi = material(prim.material);
                    const I = prim.indices != null ? acc(prim.indices, 1) : [...Array(count).keys()];
                    for (let k = 0; k + 2 < I.length; k += 3) m.tris.push({ v: [base + I[k], base + I[k + 1], base + I[k + 2]], part: pt, mat: mi });
                }
            }
            for (const c of n.children || []) visit(c, mat, depth + 1);
        };
        const id = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
        const scene = (doc.scenes || [])[doc.scene || 0];
        if (scene) for (const n of scene.nodes || []) visit(n, id, 0);
        else {
            const child = new Set();
            for (const n of doc.nodes || []) for (const c of n.children || []) child.add(c);
            (doc.nodes || []).forEach((_, i) => { if (!child.has(i)) visit(i, id, 0); });
        }
    }
    // The model's bounds: { lo, hi, center, radius }.
    S.bounds = function (m) {
        const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
        for (let i = 0; i < m.pos.length; i += 3) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], m.pos[i + k]); hi[k] = Math.max(hi[k], m.pos[i + k]); }
        const center = [0, 1, 2].map((k) => (lo[k] + hi[k]) / 2);
        let r2 = 0;
        for (let i = 0; i < m.pos.length; i += 3) r2 = Math.max(r2, (m.pos[i] - center[0]) ** 2 + (m.pos[i + 1] - center[1]) ** 2 + (m.pos[i + 2] - center[2]) ** 2);
        return { lo, hi, center, radius: Math.sqrt(r2) || 1 };
    };

    // ── models: drawn (as the engine draws them: models.cpp) ──────────────────
    S.rotation = function (yaw, pitch, roll) {
        const r = Math.PI / 180;
        const cy = Math.cos(yaw * r), sy = Math.sin(yaw * r), cp = Math.cos(pitch * r), sp = Math.sin(pitch * r), cr = Math.cos((roll || 0) * r), sr = Math.sin((roll || 0) * r);
        const Y = [cy, 0, sy, 0, 1, 0, -sy, 0, cy], X = [1, 0, 0, 0, cp, -sp, 0, sp, cp], Z = [cr, -sr, 0, sr, cr, 0, 0, 0, 1];
        const mul = (A, B) => { const o = []; for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) o.push(A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j]); return o; };
        return mul(Z, mul(X, Y));
    };
    // How far (degrees) a direction of the model, turned, is from pointing at the player.
    S.facingAngle = function (yaw, pitch, roll, d) {
        const m = S.rotation(yaw, pitch, roll);
        const z = m[6] * d[0] + m[7] * d[1] + m[8] * d[2];
        const len = Math.hypot(d[0], d[1], d[2]) || 1;
        return Math.acos(Math.max(-1, Math.min(1, z / len))) * 180 / Math.PI;
    };
    // Draws a model into a w by h picture: { rgba (Uint8ClampedArray), tri (Int32Array: the triangle at each point),
    // view } with opts { yaw, pitch, roll, zoom, fov, hidden: Set, tint: Map part -> [r, g, b, a] }; textures: a
    // material's index to { w, h, data } (none: its color alone).
    S.drawModel = function (m, w, h, opts, textures) {
        opts = opts || {};
        const b = S.bounds(m);
        const rot = S.rotation(numOr(opts.yaw, 0), numOr(opts.pitch, 0), numOr(opts.roll, 0));
        const half = numOr(opts.fov, 30) * Math.PI / 360;
        const dist = Math.max(1.05, 1.08 / Math.sin(half) / Math.max(0.05, numOr(opts.zoom, 1)));
        const f = (Math.min(w, h) / 2) / Math.tan(half), cx = w / 2, cy = h / 2, s = 1 / b.radius;
        const toView = (i) => {
            const q = [(m.pos[i * 3] - b.center[0]) * s, (m.pos[i * 3 + 1] - b.center[1]) * s, (m.pos[i * 3 + 2] - b.center[2]) * s];
            return [rot[0] * q[0] + rot[1] * q[1] + rot[2] * q[2], rot[3] * q[0] + rot[4] * q[1] + rot[5] * q[2], dist - (rot[6] * q[0] + rot[7] * q[1] + rot[8] * q[2])];
        };
        const rgba = new Uint8ClampedArray(w * h * 4), tri = new Int32Array(w * h).fill(-1), depth = new Float32Array(w * h);
        const light = [-0.42, 0.62, -0.66], amb = 0.38;
        const ll = Math.hypot(...light);
        const hidden = opts.hidden || new Set(), tint = opts.tint || new Map();
        const vs = [];
        for (let i = 0; i < m.pos.length / 3; i++) vs.push(toView(i));
        m.tris.forEach((t, ti) => {
            if (hidden.has(m.parts[t.part])) return;
            const P = t.v.map((i) => vs[i]);
            if (P.some((p) => p[2] <= 0.02)) return;
            const u = [P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]], v = [P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]];
            let n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]];
            const nl = Math.hypot(...n) || 1;
            n = n.map((x) => x / nl);
            if (n[0] * -P[0][0] + n[1] * -P[0][1] + n[2] * -P[0][2] < 0) n = n.map((x) => -x);
            const lit = amb + (1 - amb) * Math.max(0, (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]) / ll);
            const sx = P.map((p) => cx + f * p[0] / p[2]), sy = P.map((p) => cy - f * p[1] / p[2]), iz = P.map((p) => 1 / p[2]);
            const area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
            if (Math.abs(area) < 1e-9) return;
            const mat = m.mats[t.mat] || null, tex = textures && textures[t.mat];
            const base = mat ? mat.color : [0.8, 0.8, 0.8, 1];
            const tn = tint.get(m.parts[t.part]);
            const uz = t.v.map((i, k) => m.uv[i * 2] * iz[k]), vz = t.v.map((i, k) => m.uv[i * 2 + 1] * iz[k]);
            const x0 = Math.max(0, Math.floor(Math.min(...sx))), x1 = Math.min(w - 1, Math.ceil(Math.max(...sx)));
            const y0 = Math.max(0, Math.floor(Math.min(...sy))), y1 = Math.min(h - 1, Math.ceil(Math.max(...sy)));
            for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
                const px = x + 0.5, py = y + 0.5;
                const w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) / area;
                const w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) / area;
                const w2 = 1 - w0 - w1;
                if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
                const z = w0 * iz[0] + w1 * iz[1] + w2 * iz[2];
                const at = y * w + x;
                if (z <= depth[at]) continue;
                let r = base[0], g = base[1], bl = base[2], a = base[3];
                if (tex) {
                    let tu = (w0 * uz[0] + w1 * uz[1] + w2 * uz[2]) / z, tv = (w0 * vz[0] + w1 * vz[1] + w2 * vz[2]) / z;
                    tu -= Math.floor(tu); tv -= Math.floor(tv);
                    const o = (Math.min(tex.h - 1, Math.floor(tv * tex.h)) * tex.w + Math.min(tex.w - 1, Math.floor(tu * tex.w))) * 4;
                    r *= tex.data[o] / 255; g *= tex.data[o + 1] / 255; bl *= tex.data[o + 2] / 255; a *= tex.data[o + 3] / 255;
                }
                if (a < 0.5) continue;
                r *= lit; g *= lit; bl *= lit;
                if (tn) { const k = tn[3] / 255; r = r * (1 - k) + tn[0] / 255 * k; g = g * (1 - k) + tn[1] / 255 * k; bl = bl * (1 - k) + tn[2] / 255 * k; }
                depth[at] = z; tri[at] = ti;
                rgba[at * 4] = r * 255; rgba[at * 4 + 1] = g * 255; rgba[at * 4 + 2] = bl * 255; rgba[at * 4 + 3] = 255;
            }
        });
        return { rgba, tri, w, h, view: { rot, dist, f, cx, cy, s, b } };
    };
    // What is at a point of a model's picture: { part, point: [x, y, z] in the model's units, normal }, or null.
    S.pickModel = function (m, shot, x, y) {
        x = Math.floor(x); y = Math.floor(y);
        if (x < 0 || y < 0 || x >= shot.w || y >= shot.h) return null;
        const ti = shot.tri[y * shot.w + x];
        if (ti < 0) return null;
        const t = m.tris[ti], V = shot.view;
        const P = t.v.map((i) => {
            const q = [(m.pos[i * 3] - V.b.center[0]) * V.s, (m.pos[i * 3 + 1] - V.b.center[1]) * V.s, (m.pos[i * 3 + 2] - V.b.center[2]) * V.s];
            const r = V.rot;
            return [r[0] * q[0] + r[1] * q[1] + r[2] * q[2], r[3] * q[0] + r[4] * q[1] + r[5] * q[2], V.dist - (r[6] * q[0] + r[7] * q[1] + r[8] * q[2])];
        });
        const d = [(x + 0.5 - V.cx) / V.f, (V.cy - (y + 0.5)) / V.f, 1];
        const e1 = P[1].map((v, k) => v - P[0][k]), e2 = P[2].map((v, k) => v - P[0][k]);
        const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
        const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        const pv = cross(d, e2), det = dot(e1, pv);
        let u = 1 / 3, v = 1 / 3;
        if (Math.abs(det) > 1e-12) {
            const tv = P[0].map((x0) => -x0);
            u = Math.max(0, Math.min(1, dot(tv, pv) / det));
            v = Math.max(0, Math.min(1 - u, dot(d, cross(tv, e1)) / det));
        }
        const A = t.v.map((i) => [m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]]);
        const point = [0, 1, 2].map((k) => A[0][k] + (A[1][k] - A[0][k]) * u + (A[2][k] - A[0][k]) * v);
        const nm = cross(A[1].map((x0, k) => x0 - A[0][k]), A[2].map((x0, k) => x0 - A[0][k]));
        const nl = Math.hypot(...nm) || 1;
        return { part: m.parts[t.part], point, normal: nm.map((x0) => x0 / nl), material: (m.mats[t.mat] || {}).name };
    };
    // Where a point of the model is drawn in the picture: [x, y], or null.
    S.projectModel = function (shot, p) {
        const V = shot.view, r = V.rot;
        const q = [(p[0] - V.b.center[0]) * V.s, (p[1] - V.b.center[1]) * V.s, (p[2] - V.b.center[2]) * V.s];
        const v = [r[0] * q[0] + r[1] * q[1] + r[2] * q[2], r[3] * q[0] + r[4] * q[1] + r[5] * q[2], V.dist - (r[6] * q[0] + r[7] * q[1] + r[8] * q[2])];
        if (v[2] <= 0.02) return null;
        return [V.cx + V.f * v[0] / v[2], V.cy - V.f * v[1] / v[2]];
    };

    // ── panoramas: drawn (as the engine draws them: panoramas.cpp) ─────────────
    // The point of a panorama a direction (r: [x, y, z]) falls on: [r, g, b], or null where its picture is not. src =
    // { kind, heading, yaw_min, yaw_max, image: { w, h, data } (a sphere's or a cylinder's picture, or a cube's
    // strip), faces: [6 of those] }; nearest points.
    S.panoramaColor = function (src, r) {
        const heading = numOr(src.heading, 0);
        const img = src.image;
        let pic = img, u, v;
        if (src.kind === "cube") {
            const ch = Math.cos(-heading * Math.PI / 180), sh = Math.sin(-heading * Math.PI / 180);
            const q = [r[0] * ch + r[2] * sh, r[1], -r[0] * sh + r[2] * ch];
            const ax = Math.abs(q[0]), ay = Math.abs(q[1]), az = Math.abs(q[2]);
            let face, s, t;
            if (az >= ax && az >= ay) { face = q[2] > 0 ? 0 : 2; s = (q[2] > 0 ? q[0] : -q[0]) / az; t = -q[1] / az; }
            else if (ax >= ay) { face = q[0] > 0 ? 1 : 3; s = (q[0] > 0 ? -q[2] : q[2]) / ax; t = -q[1] / ax; }
            else { face = q[1] > 0 ? 4 : 5; s = q[0] / ay; t = (q[1] > 0 ? q[2] : -q[2]) / ay; }
            let size, ox = 0;
            if (img) { size = img.h; ox = face * size; } else { pic = src.faces && src.faces[face]; if (!pic) return null; size = pic.w; }
            u = ox + Math.min(size - 1, Math.floor((s + 1) / 2 * size)); v = Math.min(pic.h - 1, Math.floor((t + 1) / 2 * pic.h));
        } else {
            if (!img) return null;
            const lo = numOr(src.yaw_min, -180), hi = numOr(src.yaw_max, 180);
            const span = hi - lo > 0.01 ? hi - lo : 360, round = span >= 359.99, from = hi - lo > 0.01 ? lo : -180;
            const flat = Math.hypot(r[0], r[2]);
            let yaw = Math.atan2(r[0], r[2]) * 180 / Math.PI - heading;
            yaw = round ? from + (((yaw - from) % 360) + 360) % 360 : S.wrap(yaw - (from + span / 2)) + from + span / 2;
            u = Math.floor((yaw - from) / span * img.w);
            if (src.kind === "cylinder") { if (flat < 1e-9) return null; v = Math.floor(img.h / 2 - img.w / (span * Math.PI / 180) * r[1] / flat); }
            else v = Math.floor((90 - Math.atan2(r[1], flat) * 180 / Math.PI) / 180 * img.h);
            if (u < 0 || u >= img.w || v < 0 || v >= img.h) return null;
        }
        const o = (v * pic.w + u) * 4;
        return [pic.data[o], pic.data[o + 1], pic.data[o + 2]];
    };
    // The panorama as a view sees it, into an ImageData-like { data, width, height } (the view's box scaled to it).
    S.drawPanorama = function (src, view, out) {
        const c = S.camera(view);
        const W = out.width, H = out.height, d = out.data;
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
            const col = S.panoramaColor(src, S.ray(c, view.x + (x + 0.5) * view.w / W, view.y + (y + 0.5) * view.h / H));
            if (!col) continue;
            const p = (y * W + x) * 4;
            d[p] = col[0]; d[p + 1] = col[1]; d[p + 2] = col[2]; d[p + 3] = 255;
        }
        return out;
    };
    // The whole panorama laid flat (yaw across from -180 to 180, pitch down from 90 to -90), for the strip view.
    S.drawStrip = function (src, out) {
        const W = out.width, H = out.height, d = out.data;
        for (let y = 0; y < H; y++) {
            const pitch = 90 - (y + 0.5) / H * 180;
            for (let x = 0; x < W; x++) {
                const col = S.panoramaColor(src, dir((x + 0.5) / W * 360 - 180, pitch));
                if (!col) continue;
                const p = (y * W + x) * 4;
                d[p] = col[0]; d[p + 1] = col[1]; d[p + 2] = col[2]; d[p + 3] = 255;
            }
        }
        return out;
    };

    // ── the project's data ────────────────────────────────────────────────────
    S.newPanorama = () => ({ picture: "", faces: null, kind: "", fov: 75, zoom_min: "", zoom_max: "", pitch_min: "", pitch_max: "", yaw_min: "", yaw_max: "",
        heading: "", start_yaw: 0, start_pitch: 0, step: "", turn_ms: "", drag: true, keys: true, edges: true, edge_pan: false, keep_view: false });
    S.newRegion = (id) => ({ id, label: "", part: "", at: null, radius: 0.1, face: null, look: "", pointer: "", when: F.newCondition(), click: [] });
    S.newModel = (file) => ({ file: file || "", start_yaw: 0, start_pitch: 0, zoom: 1, zoom_min: "", zoom_max: "", axes: "both", drag_speed: "", key_step: "",
        rect: null, parts: [], regions: [] });
    S.normalizeModel = function (md) {
        if (!md || typeof md !== "object") return null;
        const x = fill(S.newModel(), md);
        x.parts = arr(x.parts).map((pt) => { const y = fill({ name: "", hidden: false, shown_when: F.newCondition(), tint: "" }, pt); y.shown_when = cond(y.shown_when); return y; });
        x.regions = arr(x.regions).map((r) => { const y = fill(S.newRegion(r.id || ""), r); y.when = cond(y.when); y.click = arr(y.click); return y; });
        return x;
    };
    S.normalizePanorama = (pn) => (pn && typeof pn === "object" ? fill(S.newPanorama(), pn) : null);
    // Every model the project shows: [{ owner: "scene" | "item", id, model }].
    S.models = function (p) {
        const out = [];
        for (const s of p.scenes) if (s.model) out.push({ owner: "scene", id: s.id, model: s.model });
        for (const it of p.items) if (it.inspect) out.push({ owner: "item", id: it.id, model: it.inspect });
        return out;
    };
    S.keyOf = (owner, id) => (owner === "item" ? "item:" + id : id);

    // ── Lua ───────────────────────────────────────────────────────────────────
    function tbl(pairs, ind) {
        const kept = pairs.filter(([, v]) => v != null && v !== "");
        if (!kept.length) return "{}";
        if (ind == null) return "{ " + kept.map(([k, v]) => (k == null ? v : k + " = " + v)).join(", ") + " }";
        return "{\n" + kept.map(([k, v]) => ind + "    " + (k == null ? v : k + " = " + v)).join(",\n") + ",\n" + ind + "}";
    }
    S.panoramaLua = function (pn) {
        const faces = pn.faces && S.FACES.some((f) => pn.faces[f]) ? tbl(S.FACES.filter((f) => pn.faces[f]).map((f) => [f, L(pn.faces[f])])) : null;
        const range = (lo, hi) => (num(lo) != null && num(hi) != null ? "{ min = " + num(lo) + ", max = " + num(hi) + " }" : null);
        const yawRange = num(pn.yaw_min) != null && num(pn.yaw_max) != null;
        return tbl([["picture", pn.picture ? L(pn.picture) : null], ["faces", faces], ["kind", pn.kind ? L(pn.kind) : null],
            ["fov", num(pn.fov)], ["zoom", range(pn.zoom_min, pn.zoom_max)], ["pitch", range(pn.pitch_min, pn.pitch_max)],
            ["range", yawRange ? "{ yaw_min = " + num(pn.yaw_min) + ", yaw_max = " + num(pn.yaw_max) + " }" : null],
            ["heading", num(pn.heading) && Number(pn.heading) !== 0 ? num(pn.heading) : null],
            ["start", Number(pn.start_yaw) || Number(pn.start_pitch) ? "{ yaw = " + numOr(pn.start_yaw, 0) + ", pitch = " + numOr(pn.start_pitch, 0) + " }" : null],
            ["step", num(pn.step)], ["turn_ms", num(pn.turn_ms)], ["drag", pn.drag === false ? "false" : null], ["keys", pn.keys === false ? "false" : null],
            ["edges", pn.edges === false ? "false" : null], ["edge_pan", pn.edge_pan ? "true" : null], ["keep_view", pn.keep_view ? "true" : null]], "    ");
    };
    S.modelLua = function (p, md, ind) {
        const parts = md.parts.filter((x) => x.name).map((x) => {
            const visible = x.shown_when && x.shown_when.terms.length ? "function() return " + F.conditionExpr(x.shown_when) + " end" : (x.hidden ? "false" : null);
            return [/^[A-Za-z_][A-Za-z0-9_]*$/.test(x.name) ? x.name : "[" + L(x.name) + "]", tbl([["visible", visible], ["tint", x.tint ? L(x.tint) : null]])];
        });
        const regions = md.regions.filter((r) => r.id).map((r) => tbl([["id", L(r.id)], ["label", r.label ? L(r.label) : null], ["part", r.part ? L(r.part) : null],
            ["at", Array.isArray(r.at) && r.at.length === 3 ? nums(r.at) : null], ["radius", Array.isArray(r.at) ? num(r.radius) : null],
            ["face", Array.isArray(r.face) && r.face.length === 3 ? nums(r.face) : null], ["look", r.look ? L(r.look) : null],
            ["pointer", r.pointer ? L(r.pointer) : null], ["when", F.conditionLua(r.when)], ["on_click", F.stepsLua(p, r.click, "region", ind + "        ")]], ind + "        "));
        const zoom = num(md.zoom_min) != null && num(md.zoom_max) != null ? "{ " + num(md.zoom_min) + ", " + num(md.zoom_max) + " }" : null;
        return tbl([["file", L(md.file)], ["start", "{ yaw = " + numOr(md.start_yaw, 0) + ", pitch = " + numOr(md.start_pitch, 0) + ", zoom = " + numOr(md.zoom, 1) + " }"],
            ["zoom", zoom], ["axes", md.axes && md.axes !== "both" ? L(md.axes) : null], ["drag_speed", num(md.drag_speed)], ["key_step", num(md.key_step)],
            ["rect", Array.isArray(md.rect) && md.rect.length === 4 ? nums(md.rect) : null],
            ["parts", parts.length ? tbl(parts, ind + "    ") : null], ["regions", regions.length ? "{\n" + regions.map((r) => ind + "        " + r).join(",\n") + ",\n" + ind + "    }" : null]], ind);
    };

    // ── the steps ─────────────────────────────────────────────────────────────
    Object.assign(F.STEPS, {
        look: { label: "Turn the view", fields: ["yaw", "pitch", "fov", "ms"] },
        look_at: { label: "Turn the view to a place", fields: ["place", "ms"] },
        inspect: { label: "Look at an item closely", fields: ["item"] },
        model_part: { label: "Show or hide a model's part", fields: ["model", "part", "show"] },
    });

    const X = {};
    X.normalize = function (out, raw) {
        out.game.model_triangles = numOr(out.game.model_triangles, "");
        for (const s of out.scenes) {
            s.panorama = S.normalizePanorama(s.panorama);
            s.model = S.normalizeModel(s.model);
        }
        for (const it of out.items) it.inspect = S.normalizeModel(it.inspect);
    };
    X.scenePairs = function (p, s, pairs) {
        if (s.panorama) pairs.push(["panorama", S.panoramaLua(s.panorama)]);
        if (s.model && s.model.file) pairs.push(["model", S.modelLua(p, s.model, "    ")]);
    };
    X.facingPairs = function (p, s, f, pairs) {
        if (!s.panorama) return;
        if (num(f.yaw) != null) pairs.push(["yaw", num(f.yaw)]);
        if (num(f.pitch) != null && Number(f.pitch) !== 0) pairs.push(["pitch", num(f.pitch)]);
    };
    X.placePairs = function (pl, pairs) {
        if (Array.isArray(pl.at) && pl.at.length >= 4) pairs.push(["at", nums(pl.at.slice(0, 4))]);
        else if (Array.isArray(pl.dirs) && pl.dirs.length >= 6) pairs.push(["dirs", "{ " + pl.dirs.map((v) => (Math.round(Number(v) * 100) / 100)).join(", ") + " }"]);
        if (pl.screen) pairs.push(["screen", "true"]);
    };
    X.itemPairs = (p, it) => (it.inspect && it.inspect.file ? [["inspect", S.modelLua(p, it.inspect, "    ")]] : []);
    X.layerPairs = function (l, pairs) {
        if (Array.isArray(l.at) && l.at.length >= 4) pairs.push(["at", nums(l.at.slice(0, 4))]);
    };
    X.stepLines = function (p, s) {
        switch (s.kind) {
            case "look": {
                const o = [num(s.ms) != null ? "ms = " + num(s.ms) : null, num(s.fov) != null ? "fov = " + num(s.fov) : null].filter(Boolean);
                return ["neo.look(" + (num(s.yaw) || "nil") + ", " + (num(s.pitch) || "nil") + (o.length ? ", { " + o.join(", ") + " }" : "") + ")"];
            }
            case "look_at": return ["neo.look_at(" + L(s.place) + (num(s.ms) != null ? ", { ms = " + num(s.ms) + " }" : "") + ")"];
            case "inspect": return ["neo.inspect(" + L(s.item) + ")"];
            case "model_part": return ["neo.model(" + L(s.model) + "):" + (s.show === false || s.show === "false" ? "hide" : "show") + "(" + L(s.part) + ")"];
        }
        return null;
    };
    X.stepFields = function (s, f) {
        switch (s.kind) {
            case "look": return ["yaw", f.text(s, "yaw", { number: true, width: "70px" }), "pitch", f.text(s, "pitch", { number: true, width: "70px" }),
                "view", f.text(s, "fov", { number: true, width: "60px", placeholder: "as is" }), "over ms", f.text(s, "ms", { number: true, width: "70px", placeholder: "300" })];
            case "look_at": return [f.text(s, "place", { placeholder: "a place of this scene" }), "over ms", f.text(s, "ms", { number: true, width: "70px", placeholder: "300" })];
            case "inspect": return [f.text(s, "item", { list: "dl-items", placeholder: "an item with a model" })];
            case "model_part": return [f.text(s, "model", { list: "dl-models", placeholder: "scene id, or item:ID" }), f.text(s, "part", { placeholder: "part" }),
                f.choice(s, "show", [["true", "shown"], ["false", "hidden"]], { bool: true })];
        }
        return null;
    };
    X.walk = function (p, fn, cfn) {
        for (const m of S.models(p)) {
            const where = m.owner === "scene" ? { kind: "scene", id: m.id } : { kind: "item", id: m.id };
            for (const r of m.model.regions) {
                const w = Object.assign({ part: "model region " + r.id }, where);
                cfn(r.when, w);
                fn(r.click, w);
            }
            for (const pt of m.model.parts) cfn(pt.shown_when, Object.assign({ part: "model part " + pt.name }, where));
        }
    };
    X.reach = function (p, follow) {
        for (const m of S.models(p)) for (const r of m.model.regions) follow(r.click);
    };
    X.words = (p) => S.models(p).flatMap((m) => m.model.regions.map((r) => r.id));
    X.lists = (p) => ({
        "dl-models": S.models(p).map((m) => S.keyOf(m.owner, m.id)),
        "dl-model-files": Object.keys(root.NeoApp && root.NeoApp.files ? root.NeoApp.files : {}).filter((f) => S.MODEL_EXT.test(f)),
    });
    X.tree = function (p, section) {
        const files = root.NeoApp && root.NeoApp.files ? Object.keys(root.NeoApp.files).filter((f) => S.MODEL_EXT.test(f)).sort() : [];
        section("models", "Models", files.map((f) => ({ kind: "model", id: f, label: f })), null);
    };

    // ── the checks ────────────────────────────────────────────────────────────
    const modelCache = new Map();
    S.modelInfo = function (path, files) {
        const b = fileOf(files, path);
        // (Read again when the file or the files beside it change.)
        const key = path + "|" + (b ? b.length : 0) + "|" + Object.keys(files || {}).length;
        if (!modelCache.has(key)) modelCache.set(key, S.readModel(path, files));
        return modelCache.get(key);
    };
    X.validate = function (p, files, add) {
        const budget = numOr(p.game.model_triangles, S.DEFAULT_TRIANGLES);
        for (const s of p.scenes) {
            const where = { kind: "scene", id: s.id };
            if (s.panorama) {
                const k = S.panoramaKind(s.panorama, files || {});
                for (const [lv, text] of k.problems) add(lv, "Scene " + s.id + ": " + text, where);
                if (s.panorama.kind && !S.KINDS.includes(s.panorama.kind)) add("error", "Scene " + s.id + ": the panorama's kind " + s.panorama.kind + " is not sphere, cylinder or cube.", where);
                const fov = numOr(s.panorama.fov, 75);
                if (fov < 10 || fov > 150) add("warning", "Scene " + s.id + ": a field of view of " + fov + " degrees is unusual (30 to 110 looks natural).", where);
                for (const pl of s.places.concat(...s.facings.map((f) => f.places))) {
                    if (Array.isArray(pl.at) && (Number(pl.at[2]) <= 0 || Number(pl.at[3]) <= 0)) add("error", "Scene " + s.id + ": the place " + pl.id + " has no size on the sphere.", Object.assign({ place: pl.id }, where));
                    if (Array.isArray(pl.at) && (Math.abs(Number(pl.at[1])) > 90)) add("error", "Scene " + s.id + ": the place " + pl.id + " is past straight up or down.", Object.assign({ place: pl.id }, where));
                }
            } else {
                for (const pl of s.places.concat(...s.facings.map((f) => f.places))) {
                    if (Array.isArray(pl.at) || Array.isArray(pl.dirs)) add("warning", "Scene " + s.id + ": the place " + pl.id + " stands by direction, but the scene has no panorama.", Object.assign({ place: pl.id }, where));
                }
            }
        }
        for (const m of S.models(p)) {
            const where = m.owner === "scene" ? { kind: "scene", id: m.id } : { kind: "item", id: m.id };
            const who = (m.owner === "scene" ? "Scene " : "Item ") + m.id;
            const md = m.model;
            if (!md.file) { add("error", who + ": its model names no file.", where); continue; }
            if (!S.MODEL_EXT.test(md.file)) { add("error", who + ": the model " + md.file + " is not an OBJ, glTF or GLB file.", where); continue; }
            const info = S.modelInfo(md.file, files || {});
            if (info.error) { add("error", who + ": the model " + md.file + " cannot be read: " + info.error + ".", where); continue; }
            for (const x of info.missing) add("error", who + ": the model " + md.file + " needs " + x + ", which is missing.", where);
            if (info.tris.length > budget) add("warning", who + ": the model " + md.file + " has " + info.tris.length + " triangles, over the game's " + budget + " (drawn in software, it is slow on phones).", where);
            const ids = new Set();
            for (const r of md.regions) {
                if (!r.id) add("error", who + ": a model region has no id.", where);
                else if (ids.has(r.id)) add("error", who + ": two model regions share the id " + r.id + ".", where);
                ids.add(r.id);
                if (r.part && !info.parts.includes(r.part)) add("error", who + ": the region " + r.id + " names the part " + r.part + ", which the model does not have (" + info.parts.join(", ") + ").", where);
                if (!r.part && !Array.isArray(r.at)) add("error", who + ": the region " + r.id + " names neither a part nor a point.", where);
            }
            for (const pt of md.parts) if (pt.name && !info.parts.includes(pt.name)) add("error", who + ": the model has no part " + pt.name + ".", where);
        }
        if (p.game.model_triangles !== "" && !(Number(p.game.model_triangles) > 0)) add("error", "The most triangles a model may have must be a number over 0.", { kind: "game" });
    };

    F.extend(X);
    root.NeoSpace = S;
    if (typeof module !== "undefined" && module.exports) module.exports = S;
})(typeof self !== "undefined" ? self : globalThis);
