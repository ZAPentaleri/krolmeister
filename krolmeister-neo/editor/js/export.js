// Part of the Krolmeister Project (2019-2026).
// Exporting a game as its own app, with no browser in it: the files of a game's own web site and of its own Windows
// program, the Windows program's icon and version put into it, the store material (icon sizes, the metadata text,
// the achievements table), and the command line for what only a build can make (the Android app). The Export page
// (js/export-page.js) and tests/release.js use it, and so does krolmeister-engine/tools/neo_export.py through Node.
(function (root) {
    "use strict";
    const E = {};
    const utf8 = new TextEncoder();

    // ── what the game is called as an app ─────────────────────────────────────
    // From the manifest (its "app" key, else its id, title and version): { id, name, file, version, code, background }.
    //   id    the app's own id where a store asks for one (Android): "com.maker.game"; made from the game's id if not said
    //   name  the name under its icon (the title if not said); file: the program's and package's file name
    //   code  a whole number that rises with each version (Android's version code): from the version if not said
    E.appInfo = function (m) {
        const a = (m && m.app) || {};
        const id = String(m.id || "game");
        const name = String(a.name || m.title || id);
        return {
            id: a.id || ("net.krolmeister.game." + id.replace(/[^a-z0-9]+/gi, "_").replace(/^(\d)/, "_$1").toLowerCase()),
            name,
            file: E.fileName(a.file || name),
            version: String(m.version || "0.1.0"),
            code: Number(a.version_code) > 0 ? Math.floor(Number(a.version_code)) : E.versionCode(m.version),
            background: a.icon_background || "#1c2030",
            icon: a.icon || m.icon || "",
        };
    };
    // A name fit for a file on every system: letters, digits, spaces, "-", "_" and "." kept.
    E.fileName = (s) => String(s).replace(/[\\/:*?"<>|]+/g, "").replace(/\s+/g, " ").trim().replace(/^\.+/, "") || "game";
    // "1.2.3" as 1002003 (each part up to 999).
    E.versionCode = function (v) {
        const parts = String(v || "0").split(".").map((x) => parseInt(x, 10) || 0);
        return Math.max(1, (parts[0] || 0) * 1000000 + Math.min(999, parts[1] || 0) * 1000 + Math.min(999, parts[2] || 0));
    };
    // Whether an id is fit for Android: two or more parts of letters, digits and "_", each beginning with a letter.
    E.goodAppId = (id) => /^[A-Za-z][A-Za-z0-9_]*(\.[A-Za-z][A-Za-z0-9_]*)+$/.test(String(id || ""));

    // ── the icon sizes ────────────────────────────────────────────────────────
    // Each picture made from the game's icon: its file, its width and height (a picture that is not square has the
    // icon in its middle, on the icon's background color), and what it is for.
    E.STORE_ICONS = [
        ["google-play/icon-512.png", 512, 512, "Google Play: the app's icon"],
        ["google-play/feature-1024x500.png", 1024, 500, "Google Play: the feature graphic"],
        ["app-store/icon-1024.png", 1024, 1024, "Apple's App Store: the app's icon"],
        ["microsoft-store/store-logo-300.png", 300, 300, "Microsoft Store: the store logo"],
        ["microsoft-store/square-150.png", 150, 150, "Microsoft Store: the medium tile"],
        ["microsoft-store/square-44.png", 44, 44, "Microsoft Store: the app list icon"],
        ["steam/client-icon-32.png", 32, 32, "Steam: the client icon"],
        ["steam/community-icon-184.png", 184, 184, "Steam: the community icon"],
        ["steam/header-capsule-460x215.png", 460, 215, "Steam: the header capsule"],
        ["itch/cover-630x500.png", 630, 500, "itch.io: the cover"],
        ["web/favicon-32.png", 32, 32, "A web site: the tab's icon"],
        ["web/apple-touch-icon-180.png", 180, 180, "A web site: the icon on an Apple device's home screen"],
        ["web/icon-192.png", 192, 192, "A web site: the icon an installed page shows"],
        ["web/icon-512.png", 512, 512, "A web site: the large icon an installed page shows"],
        ["android/mipmap-mdpi-48.png", 48, 48, "Android: the launcher icon (mdpi)"],
        ["android/mipmap-hdpi-72.png", 72, 72, "Android: the launcher icon (hdpi)"],
        ["android/mipmap-xhdpi-96.png", 96, 96, "Android: the launcher icon (xhdpi)"],
        ["android/mipmap-xxhdpi-144.png", 144, 144, "Android: the launcher icon (xxhdpi)"],
        ["android/mipmap-xxxhdpi-192.png", 192, 192, "Android: the launcher icon (xxxhdpi)"],
        ["windows/icon-256.png", 256, 256, "Windows: the largest of the program's icons"],
    ].map(([file, w, h, what]) => ({ file, w, h, what }));
    E.WINDOWS_ICON_SIZES = [16, 24, 32, 48, 64, 128, 256];
    // A game's own web site's icons: its file, its size.
    E.SITE_ICONS = [["favicon.png", 32], ["apple-touch-icon.png", 180], ["icon-192.png", 192], ["icon-512.png", 512]];

    // ── the Windows program: its resources ────────────────────────────────────
    const RT_ICON = 3, RT_GROUP_ICON = 14, RT_VERSION = 16, LANG = 0x0409;

    function view(bytes) { return new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength); }
    function align(n, a) { return Math.ceil(n / a) * a; }

    // The program's layout: { pe, opt, plus (PE32+), sections: [{name, vsize, va, rawSize, raw, at}], tableEnd,
    // headersSize, fileAlign, sectionAlign, dirAt (the resources' entry in the data directories) }.
    function peLayout(bytes) {
        const d = view(bytes);
        if (d.getUint16(0, true) !== 0x5A4D) throw new Error("this is not a Windows program (no MZ)");
        const pe = d.getUint32(0x3C, true);
        if (d.getUint32(pe, true) !== 0x00004550) throw new Error("this is not a Windows program (no PE)");
        const count = d.getUint16(pe + 6, true);
        const optSize = d.getUint16(pe + 20, true);
        const opt = pe + 24;
        const magic = d.getUint16(opt, true);
        const plus = magic === 0x20B;
        if (!plus && magic !== 0x10B) throw new Error("the program's header is of an unknown kind");
        const dirs = opt + (plus ? 112 : 96);
        const table = opt + optSize;
        const sections = [];
        for (let i = 0; i < count; i++) {
            const at = table + i * 40;
            let name = "";
            for (let k = 0; k < 8 && bytes[at + k]; k++) name += String.fromCharCode(bytes[at + k]);
            sections.push({ name, vsize: d.getUint32(at + 8, true), va: d.getUint32(at + 12, true), rawSize: d.getUint32(at + 16, true),
                raw: d.getUint32(at + 20, true), at });
        }
        return { pe, opt, plus, sections, table, tableEnd: table + count * 40, headersSize: d.getUint32(opt + 60, true),
            sectionAlign: d.getUint32(opt + 32, true), fileAlign: d.getUint32(opt + 36, true), dirAt: dirs + 2 * 8 };
    }
    function rvaToOffset(layout, rva) {
        for (const s of layout.sections) {
            if (rva >= s.va && rva < s.va + Math.max(s.vsize, s.rawSize)) return s.raw + (rva - s.va);
        }
        throw new Error("an address the program's sections do not hold");
    }

    // The program's resources as a tree: [{ key, items: [{ key, items: [{ key, data, codepage }] }] }], each key a
    // number or a name, in the order the program holds them.
    E.peResources = function (bytes) {
        const layout = peLayout(bytes);
        const d = view(bytes);
        const rva = d.getUint32(layout.dirAt, true);
        if (!rva) return [];
        const base = rvaToOffset(layout, rva);
        const nameAt = (off) => {
            const at = base + off, n = d.getUint16(at, true);
            let s = "";
            for (let i = 0; i < n; i++) s += String.fromCharCode(d.getUint16(at + 2 + 2 * i, true));
            return s;
        };
        const dir = (off, depth) => {
            const at = base + off;
            const n = d.getUint16(at + 12, true) + d.getUint16(at + 14, true);
            const out = [];
            for (let i = 0; i < n; i++) {
                const e = at + 16 + i * 8;
                const id = d.getUint32(e, true), to = d.getUint32(e + 4, true);
                const key = id & 0x80000000 ? nameAt(id & 0x7FFFFFFF) : id;
                if (to & 0x80000000) out.push({ key, items: dir(to & 0x7FFFFFFF, depth + 1) });
                else {
                    const leaf = base + to;
                    const dataRva = d.getUint32(leaf, true), size = d.getUint32(leaf + 4, true);
                    const from = rvaToOffset(layout, dataRva);
                    out.push({ key, data: bytes.slice(from, from + size), codepage: d.getUint32(leaf + 8, true) });
                }
            }
            return out;
        };
        return dir(0, 0);
    };

    // The resource section for a tree (as E.peResources gives), laid out at the address `rva`.
    function resourceSection(tree, rva) {
        const sorted = (items) => items.filter((x) => typeof x.key === "string").concat(
            items.filter((x) => typeof x.key === "number").sort((a, b) => a.key - b.key));
        const dirs = [], leaves = [], names = new Map();
        // (Breadth first: the directory of types, then each type's directory of names, then each name's of languages.)
        const walk = (items) => {
            const node = { items: sorted(items) };
            dirs.push(node);
            return node;
        };
        const top = walk(tree);
        for (let i = 0; i < dirs.length; i++) {
            for (const it of dirs[i].items) {
                if (it.items) it.node = walk(it.items);
                else leaves.push(it);
                if (typeof it.key === "string" && !names.has(it.key)) names.set(it.key, 0);
            }
        }
        let size = 0;
        for (const n of dirs) { n.off = size; size += 16 + 8 * n.items.length; }
        for (const l of leaves) { l.off = size; size += 16; }
        for (const k of names.keys()) { names.set(k, size); size += 2 + 2 * k.length; }
        size = align(size, 8);
        for (const l of leaves) { l.dataOff = size; size = align(size + l.data.length, 8); }
        const out = new Uint8Array(size);
        const d = view(out);
        for (const n of dirs) {
            const named = n.items.filter((x) => typeof x.key === "string").length;
            d.setUint16(n.off + 12, named, true);
            d.setUint16(n.off + 14, n.items.length - named, true);
            n.items.forEach((it, i) => {
                const e = n.off + 16 + i * 8;
                d.setUint32(e, typeof it.key === "string" ? (0x80000000 | names.get(it.key)) >>> 0 : it.key, true);
                d.setUint32(e + 4, it.items ? (0x80000000 | it.node.off) >>> 0 : it.off, true);
            });
        }
        for (const l of leaves) {
            d.setUint32(l.off, rva + l.dataOff, true);
            d.setUint32(l.off + 4, l.data.length, true);
            d.setUint32(l.off + 8, l.codepage || 0, true);
            out.set(l.data, l.dataOff);
        }
        for (const [k, at] of names) {
            d.setUint16(at, k.length, true);
            for (let i = 0; i < k.length; i++) d.setUint16(at + 2 + 2 * i, k.charCodeAt(i), true);
        }
        void top;
        return out;
    }

    // The PE checksum, as the system's own tools reckon it.
    function peChecksum(bytes, at) {
        let sum = 0;
        const d = view(bytes);
        const n = bytes.length & ~1;
        for (let i = 0; i < n; i += 2) {
            if (i === at || i === at + 2) continue;
            sum += d.getUint16(i, true);
            sum = (sum & 0xFFFF) + (sum >>> 16);
        }
        if (bytes.length & 1) { sum += bytes[bytes.length - 1]; sum = (sum & 0xFFFF) + (sum >>> 16); }
        sum = (sum & 0xFFFF) + (sum >>> 16);
        return (sum + bytes.length) >>> 0;
    }

    // An icon group's resource for pictures [{ size, png }] given the ids first, first + 1 ...
    function iconGroup(pictures, first) {
        const out = new Uint8Array(6 + 14 * pictures.length);
        const d = view(out);
        d.setUint16(2, 1, true);
        d.setUint16(4, pictures.length, true);
        pictures.forEach((p, i) => {
            const e = 6 + 14 * i;
            out[e] = p.size >= 256 ? 0 : p.size;
            out[e + 1] = p.size >= 256 ? 0 : p.size;
            d.setUint16(e + 4, 1, true);
            d.setUint16(e + 6, 32, true);
            d.setUint32(e + 8, p.png.length, true);
            d.setUint16(e + 12, first + i, true);
        });
        return out;
    }

    // A version resource (VS_VERSIONINFO) for { version: "1.2.3", strings: { CompanyName, FileDescription, ... } }.
    E.versionResource = function (info) {
        const nums = String(info.version || "0").split(".").map((x) => parseInt(x, 10) || 0).concat([0, 0, 0, 0]).slice(0, 4);
        const fixed = new Uint8Array(52);
        const f = view(fixed);
        f.setUint32(0, 0xFEEF04BD, true);
        f.setUint32(4, 0x00010000, true);
        for (const at of [8, 16]) {
            f.setUint32(at, ((nums[0] & 0xFFFF) << 16 | (nums[1] & 0xFFFF)) >>> 0, true);
            f.setUint32(at + 4, ((nums[2] & 0xFFFF) << 16 | (nums[3] & 0xFFFF)) >>> 0, true);
        }
        f.setUint32(24, 0x3F, true);
        f.setUint32(32, 0x00040004, true);
        f.setUint32(36, 1, true);
        const wide = (s) => { const o = new Uint8Array(2 * (s.length + 1)); for (let i = 0; i < s.length; i++) view(o).setUint16(2 * i, s.charCodeAt(i), true); return o; };
        // (A node: its length, its value's length, whether the value is text, its key, the value and its children,
        // each on a four-byte boundary.)
        const node = (key, value, text, kids) => {
            const head = 6 + 2 * (key.length + 1);
            const valueAt = align(head, 4);
            let size = valueAt + (value ? value.length : 0);
            const parts = [];
            for (const k of kids || []) { size = align(size, 4); parts.push([size, k]); size += k.length; }
            const out = new Uint8Array(size);
            const d = view(out);
            d.setUint16(0, size, true);
            d.setUint16(2, value ? (text ? value.length / 2 : value.length) : 0, true);
            d.setUint16(4, text ? 1 : 0, true);
            out.set(wide(key), 6);
            if (value) out.set(value, valueAt);
            for (const [at, k] of parts) out.set(k, at);
            return out;
        };
        const strings = Object.entries(info.strings || {}).filter(([, v]) => v != null && v !== "")
            .map(([k, v]) => node(k, wide(String(v)), true));
        const table = node("040904B0", null, true, strings);
        const translation = new Uint8Array(4);
        view(translation).setUint16(0, LANG, true);
        view(translation).setUint16(2, 1200, true);
        return node("VS_VERSION_INFO", fixed, false, [node("StringFileInfo", null, true, [table]),
            node("VarFileInfo", null, true, [node("Translation", translation, false)])]);
    };

    // The program with its icon and version put in: { icons: [{ size, png }], version: { version, strings } }. The
    // resources it had stay; its icons and version are replaced. The new resources go in a section added at the end.
    E.peWithResources = function (bytes, what) {
        const layout = peLayout(bytes);
        let tree = E.peResources(bytes).map((t) => ({ key: t.key, items: t.items }));
        const put = (type, items) => {
            tree = tree.filter((t) => t.key !== type);
            if (items.length) tree.push({ key: type, items });
        };
        if (what.icons && what.icons.length) {
            const pictures = what.icons.slice().sort((a, b) => b.size - a.size);
            put(RT_ICON, pictures.map((p, i) => ({ key: i + 1, items: [{ key: LANG, data: p.png }] })));
            put(RT_GROUP_ICON, [{ key: 1, items: [{ key: LANG, data: iconGroup(pictures, 1) }] }]);
        }
        if (what.version) put(RT_VERSION, [{ key: 1, items: [{ key: LANG, data: E.versionResource(what.version) }] }]);
        if (layout.tableEnd + 40 > layout.headersSize) throw new Error("the program has no room in its header for one more section");
        for (let i = layout.tableEnd; i < layout.tableEnd + 40; i++) {
            if (bytes[i] !== 0) throw new Error("the program's header holds something where one more section would go");
        }
        const last = layout.sections.reduce((a, s) => (s.va > a.va ? s : a), layout.sections[0]);
        const va = align(last.va + Math.max(last.vsize, last.rawSize), layout.sectionAlign);
        const section = resourceSection(tree, va);
        const rawAt = align(bytes.length, layout.fileAlign);
        const rawSize = align(section.length, layout.fileAlign);
        const out = new Uint8Array(rawAt + rawSize);
        out.set(bytes, 0);
        out.set(section, rawAt);
        const d = view(out);
        const at = layout.tableEnd;
        const name = ".rsrc";
        for (let i = 0; i < 8; i++) out[at + i] = i < name.length ? name.charCodeAt(i) : 0;
        d.setUint32(at + 8, section.length, true);
        d.setUint32(at + 12, va, true);
        d.setUint32(at + 16, rawSize, true);
        d.setUint32(at + 20, rawAt, true);
        d.setUint32(at + 36, 0x40000040, true);
        // (The section that held the resources before keeps its bytes, now unused, under another name.)
        const oldRva = view(bytes).getUint32(layout.dirAt, true);
        for (const s of layout.sections) {
            if (oldRva && s.name === ".rsrc" && oldRva >= s.va && oldRva < s.va + Math.max(s.vsize, s.rawSize)) {
                const was = ".rsrc0";
                for (let i = 0; i < 8; i++) out[s.at + i] = i < was.length ? was.charCodeAt(i) : 0;
            }
        }
        d.setUint16(layout.pe + 6, layout.sections.length + 1, true);
        d.setUint32(layout.opt + 56, align(va + section.length, layout.sectionAlign), true);
        d.setUint32(layout.opt + 8, d.getUint32(layout.opt + 8, true) + rawSize, true);
        d.setUint32(layout.dirAt, va, true);
        d.setUint32(layout.dirAt + 4, section.length, true);
        d.setUint32(layout.opt + 64, 0, true);
        d.setUint32(layout.opt + 64, peChecksum(out, layout.opt + 64), true);
        return out;
    };

    // The version resource's words for a game: its title, maker and version, the program's file name.
    E.versionStrings = function (m, info) {
        return {
            version: info.version,
            strings: { CompanyName: m.maker || "", FileDescription: m.title || info.name, FileVersion: info.version,
                InternalName: info.file, OriginalFilename: info.file + ".exe", ProductName: m.title || info.name,
                ProductVersion: info.version, LegalCopyright: m.year && m.maker ? "(c) " + m.year + " " + m.maker : "" },
        };
    };

    // ── a game's own web site ─────────────────────────────────────────────────
    function escapeHtml(s) { return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;"); }

    // The site's page: the browser client's index.html made the game's own (its title, its package, its icons).
    E.sitePage = function (html, m, info, packageName) {
        const title = escapeHtml(m.title || info.name);
        let out = String(html);
        if (!/<meta name="krol-game" content="">/.test(out)) throw new Error("the browser client's page has no krol-game line: it is from a player too old for a game's own site");
        out = out.replace(/<title>[^<]*<\/title>/, "<title>" + title + "</title>");
        out = out.replace('<meta name="krol-game" content="">', '<meta name="krol-game" content="' + escapeHtml(packageName) + '">\n' +
            '<link rel="icon" href="favicon.png">\n<link rel="apple-touch-icon" href="apple-touch-icon.png">\n<link rel="manifest" href="manifest.webmanifest">\n' +
            (m.maker ? '<meta name="author" content="' + escapeHtml(m.maker) + '">\n' : "") +
            (m.store && m.store.summary ? '<meta name="description" content="' + escapeHtml(m.store.summary) + '">\n' : ""));
        out = out.replace(/(<p id="version"[^>]*>)Krolmeister /, "$1" + title + " " + escapeHtml(info.version) + " · played by Krolmeister ");
        if (!/class="neo"/.test(out)) out = out.replace('<html lang="en">', '<html lang="en" class="neo">');
        return out;
    };
    E.webManifest = function (m, info) {
        return JSON.stringify({ name: m.title || info.name, short_name: info.name, start_url: "./", display: "fullscreen",
            background_color: info.background, theme_color: info.background,
            icons: [{ src: "icon-192.png", sizes: "192x192", type: "image/png" }, { src: "icon-512.png", sizes: "512x512", type: "image/png" }] }, null, 2) + "\n";
    };

    // The NEO player's files from a player's folder ({ path: bytes }): the folder itself when its player-files.json is
    // the NEO player's; the folder its list names ("neo": "neo/") when it is the web site's player, which plays the
    // original games' packages too.
    E.neoPlayer = function (folder) {
        if (!folder["player-files.json"]) throw new Error("that folder is not the browser client for a web site (it has no player-files.json)");
        const list = JSON.parse(new TextDecoder().decode(folder["player-files.json"]));
        if (list.flavor === "neo") return folder;
        if (!list.neo) throw new Error("that folder holds no NEO browser client");
        const out = {};
        for (const p of Object.keys(folder)) if (p.startsWith(list.neo)) out[p.slice(list.neo.length)] = folder[p];
        if (!out["player-files.json"]) throw new Error("the NEO browser client is missing from that folder (" + list.neo + ")");
        return E.neoPlayer(out);
    };

    // The site's files: [[path, bytes]]. player: { path: bytes } (the NEO browser client's files, as its
    // player-files.json lists them); icons: { "favicon.png": bytes, ... } (E.SITE_ICONS).
    E.siteMembers = function (player, packageBytes, m, icons) {
        const info = E.appInfo(m);
        const packageName = (m.id || "game") + ".krolpkg";
        if (!player["index.html"]) throw new Error("the browser client's files have no index.html");
        const out = [["index.html", utf8.encode(E.sitePage(new TextDecoder().decode(player["index.html"]), m, info, packageName))]];
        for (const path of Object.keys(player).sort()) {
            if (path === "index.html" || path === "player-files.json") continue;
            out.push([path, player[path]]);
        }
        out.push([packageName, packageBytes]);
        for (const [name] of E.SITE_ICONS) if (icons && icons[name]) out.push([name, icons[name]]);
        out.push(["manifest.webmanifest", utf8.encode(E.webManifest(m, info))]);
        return out;
    };

    // The Windows program's files: [[path, bytes]], in a folder of the game's name: the player (a NEO build of the
    // Windows client) named for the game, with its icon and version, and the package beside it of the same name.
    // icons: [{ size, png }] (E.WINDOWS_ICON_SIZES).
    E.windowsMembers = function (exeBytes, packageBytes, m, icons) {
        const info = E.appInfo(m);
        const exe = E.peWithResources(exeBytes, { icons, version: E.versionStrings(m, info) });
        return [[info.file + "/" + info.file + ".exe", exe], [info.file + "/" + info.file + ".krolpkg", packageBytes]];
    };

    // ── store material ────────────────────────────────────────────────────────
    // The game's metadata as a short text file, for filling in a store's pages.
    E.metadataText = function (m) {
        const info = E.appInfo(m);
        const s = m.store || {};
        const lines = [
            "Title: " + (m.title || ""),
            "Version: " + info.version + " (version code " + info.code + ")",
            "App id: " + info.id,
            "Maker: " + (m.maker || ""),
            "Year: " + (m.year || ""),
        ];
        for (const [key, label] of [["summary", "Summary"], ["genre", "Genre"], ["rating", "Content rating"], ["website", "Website"],
            ["contact", "Contact"], ["keywords", "Keywords"], ["languages", "Languages"]]) {
            if (s[key]) lines.push(label + ": " + s[key]);
        }
        if (Array.isArray(m.achievements) && m.achievements.length) lines.push("Achievements: " + m.achievements.length);
        lines.push("", "Description:", s.description || m.title || "", "");
        return lines.join("\n");
    };

    // The achievements as a table a store integration can map: [{ id, name, description, hidden, icon, store_id }],
    // as JSON and as CSV.
    E.achievementsTable = function (m) {
        const rows = (Array.isArray(m.achievements) ? m.achievements : []).map((a, i) => ({
            order: i + 1, id: a.id, name: a.name || a.id, description: a.description || "", hidden: !!a.hidden,
            icon: a.icon || "", steam_api_name: "", google_play_id: "", apple_id: "", xbox_id: "",
        }));
        const cell = (v) => { const t = String(v); return /[",\n]/.test(t) ? "\"" + t.replace(/"/g, "\"\"") + "\"" : t; };
        const columns = ["order", "id", "name", "description", "hidden", "icon", "steam_api_name", "google_play_id", "apple_id", "xbox_id"];
        const csv = [columns.join(",")].concat(rows.map((r) => columns.map((c) => cell(r[c])).join(","))).join("\n") + "\n";
        return { rows, json: JSON.stringify({ game: m.id, version: m.version, achievements: rows }, null, 2) + "\n", csv };
    };

    // ── the command lines for the tool ────────────────────────────────────────
    // The tool's command for a target ("android", "windows", "web", "store"), for the package at `pkg`.
    // opts: { keystore (a signing properties file), out, release }.
    E.toolCommand = function (target, pkg, opts) {
        opts = opts || {};
        const q = (s) => /[\s"]/.test(s) ? "\"" + String(s).replace(/"/g, "\\\"") + "\"" : s;
        const parts = ["python", "krolmeister-engine/tools/neo_export.py", target, q(pkg)];
        if (opts.out) parts.push("--out", q(opts.out));
        if (target === "android" && opts.keystore) parts.push("--signing", q(opts.keystore));
        if (target === "store" && opts.shots) parts.push("--shots", q(opts.shots));
        return parts.join(" ");
    };

    root.NeoExport = E;
    if (typeof module !== "undefined" && module.exports) module.exports = E;
})(typeof self !== "undefined" ? self : globalThis);
