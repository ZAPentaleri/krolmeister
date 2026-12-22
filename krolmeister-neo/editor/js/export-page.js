// Part of the Krolmeister Project (2019-2026).
// The Export page: the release checklist, the app's name and id and the store's words, the versions released and
// the upgrade table for old saves, and the exports: a game's own web site and Windows program made here in the
// browser, the store material, and the exact command for what only a build makes (the Android app, screenshots).
(function (root) {
    "use strict";
    const F = root.NeoFormat, R = root.NeoRelease, E = root.NeoExport, Z = root.NeoZip, PJ = root.NeoProject;
    const { h, text, choice, form, table } = root.NeoForms;
    const A = () => root.NeoApp;
    const P = root.NeoPanels;

    // ── pictures made from the game's icon ────────────────────────────────────
    // The icon drawn at w by h (fitted in the middle, on the background color where the shape is not square): PNG bytes.
    function iconPng(img, w, hgt, background) {
        const c = document.createElement("canvas");
        c.width = w; c.height = hgt;
        const g = c.getContext("2d");
        g.imageSmoothingEnabled = true;
        g.imageSmoothingQuality = "high";
        if (w !== hgt) { g.fillStyle = background; g.fillRect(0, 0, w, hgt); }
        const side = w === hgt ? w : Math.round(Math.min(w, hgt) * 0.8);
        g.drawImage(img, Math.round((w - side) / 2), Math.round((hgt - side) / 2), side, side);
        return new Promise((ok, no) => c.toBlob((b) => (b ? b.arrayBuffer().then((x) => ok(new Uint8Array(x)), no) : no(new Error("the picture could not be made"))), "image/png"));
    }
    function loadIcon(path) {
        return new Promise((ok, no) => {
            const url = A().url(path);
            if (!url) { no(new Error("the game's icon " + path + " is not in the project")); return; }
            const img = new Image();
            img.onload = () => ok(img);
            img.onerror = () => no(new Error("the game's icon " + path + " could not be read"));
            img.src = url;
        });
    }
    function iconPath(p) { return p.release.app.icon || p.game.icon; }

    // ── the checklist ─────────────────────────────────────────────────────────
    // Each line: { id, ok (true, false or null: not known), text, act: [label, fn] }.
    R.checklist = function (p, problems, iconSize) {
        const out = [];
        const last = R.lastRelease(p);
        const raised = !last || R.compareVersions(p.game.version, last.version) > 0;
        out.push({ id: "version", ok: raised, text: last ? (raised ? "Version raised: " + p.game.version + " (last released: " + last.version + ")."
            : "Version not raised: " + p.game.version + " was released already. Raise it on the game's page.") : "First release: version " + p.game.version + ".",
            act: raised ? null : ["Open the game's page", () => A().open({ kind: "game" })] });
        // (The solvability check: Check solvable on the Progression page, js/solvability*.js. Its last report of a
        // whole game, this session, says whether the game was found winnable.)
        const SVP = root.NeoSolvePanel, SV = root.NeoSolve;
        const result = SVP && SVP.ui && SVP.ui.result;
        const report = result && result.report && result.report.mode !== "puzzle" && result.report.mode !== "puzzles" ? result.report : null;
        const openSolver = ["Check solvable", () => A().open({ kind: "progress" })];
        if (report) {
            const errors = SV && SV.problems ? SV.problems(report).filter((x) => x.level === "error").length : 0;
            const ok = !!report.winnable && errors === 0;
            out.push({ id: "solvable", ok, text: "Solvability: " + (SV && SV.summary ? SV.summary(report) : (report.winnable ? "winnable" : "not winnable")) + ".", act: ok ? null : openSolver });
        } else {
            out.push({ id: "solvable", ok: null, text: "Solvability: not checked yet this session. Check solvable, on the Progression page, proves the game can be won and each puzzle solved.", act: openSolver });
        }
        const errors = problems.filter((x) => x.level === "error").length, warnings = problems.filter((x) => x.level === "warning").length;
        out.push({ id: "checks", ok: errors === 0 && warnings === 0, text: errors || warnings ? "The checks: " + errors + " errors, " + warnings + " warnings (in the list below the page)." : "Every check is clean." });
        const icon = iconPath(p);
        let iconOk = !!icon && !!A().files[icon];
        let iconText = !icon ? "No icon: give the game one on its page (a square PNG, 1024 points or more)." : !iconOk ? "The icon " + icon + " is missing." : "The icon: " + icon + ".";
        if (iconOk && iconSize) {
            if (iconSize[0] !== iconSize[1]) { iconOk = false; iconText = "The icon " + icon + " is not square (" + iconSize[0] + " by " + iconSize[1] + ")."; }
            else if (iconSize[0] < 512) { iconOk = false; iconText = "The icon " + icon + " is " + iconSize[0] + " points: stores ask for 512 at least (1024 for some)."; }
            else iconText = "The icon: " + icon + " (" + iconSize[0] + " points" + (iconSize[0] < 1024 ? "; 1024 would suit every store" : "") + ").";
        }
        out.push({ id: "icons", ok: iconOk, text: iconText, act: iconOk ? null : ["Open the game's page", () => A().open({ kind: "game" })] });
        out.push({ id: "credits", ok: p.credits.on && p.credits.sections.length > 0, text: p.credits.on && p.credits.sections.length ? "Credits: " + p.credits.sections.length + " sections." : "No credits yet.", act: ["Open the credits", () => A().open({ kind: "credits" })] });
        const id = p.release.app.id;
        out.push({ id: "app-id", ok: id ? E.goodAppId(id) : null, text: id ? "App id: " + id + "." : "No app id of your own yet (Android and other stores ask for one, as com.maker.game)." });
        return out;
    };

    // ── the page ──────────────────────────────────────────────────────────────
    P.export = function () {
        const p = A().project;
        const m = F.compileManifest(p);
        const info = E.appInfo(m);
        const status = h("p.hint.export-status", { "aria-live": "polite" });
        const say = (t) => { status.textContent = t; };
        const busy = async (what, fn) => {
            say(what + "…");
            try { await fn(); } catch (e) { console.error(e); say(what + ": not done: " + (e && e.message ? e.message : e)); }
        };
        const pkgBytes = () => PJ.packageBytes(p, A().files);
        const name = info.file;

        // The checklist, with the icon's size once it has loaded.
        const listEl = h("div.checklist");
        const drawList = (size) => {
            listEl.textContent = "";
            for (const c of R.checklist(p, A().problems || [], size)) {
                listEl.append(h("div.notice." + (c.ok === true ? "success" : c.ok === false ? "danger" : "warning") + ".check-row", null,
                    h("span.mark", { text: c.ok === true ? "✓" : c.ok === false ? "✗" : "?" }), " " + c.text,
                    c.act ? h("button.small", { text: c.act[0], onclick: c.act[1] }) : null));
            }
        };
        drawList(null);
        if (iconPath(p) && A().files[iconPath(p)]) loadIcon(iconPath(p)).then((img) => drawList([img.naturalWidth, img.naturalHeight]), () => {});

        // The versions: what changed since the last release, the upgrade's own rows, the steps before.
        const last = R.lastRelease(p);
        const changes = R.changesSince(p);
        const pend = p.release.pending;
        const step = R.pendingStep(p);
        const versions = h("div", null,
            h("p", { text: last ? "Last released: " + last.version + (last.date ? " (" + last.date + ")" : "") + ". Now: " + p.game.version + "." : "Nothing released yet. Mark a version released once it is out: from then on, renames and removals are tracked, so that saves of that version carry over to the next." }),
            last ? h("div", null,
                h("h4", { text: "Changed since " + last.version + " (tracked as you work)" }),
                changes.length ? h("ul", null, ...changes.map((c) => h("li", { text: c.to == null ? "removed " + R.KIND_WORDS[c.list] + " " + c.from : R.KIND_WORDS[c.list] + " " + c.from + " renamed " + c.to }))) : h("p.hint", { text: "No renames or removals." }),
                h("h4", { text: "Values carried over to new ones" }),
                table(pend.map, [{ key: "kind", label: "Of", width: "90px", opts: { placeholder: "vars" } }, { key: "name", label: "Name", width: "180px", opts: { list: "dl-vars" } },
                    { key: "from", label: "Old value", width: "140px" }, { key: "to", label: "New value", width: "140px" }], () => ({ kind: "vars", name: "", from: "", to: "" }), { addLabel: "+ value" }),
                h("h4", { text: "Values an older save does not have yet" }),
                table(pend.set, [{ key: "kind", label: "Of", width: "90px", opts: { placeholder: "flags" } }, { key: "name", label: "Name", width: "180px", opts: { list: "dl-flags" } },
                    { key: "value", label: "Value", width: "140px" }], () => ({ kind: "flags", name: "", value: "true" }), { addLabel: "+ value" }),
                form([
                    ["A removed scene", text(pend, "scene", { list: "dl-scenes", placeholder: "where its saves go (the start if not said)" })],
                    ["Refuse older saves", text(pend, "refuse", { placeholder: "leave empty; or why saves before " + p.game.version + " cannot carry over" })],
                ]),
                h("p.hint", { text: "For anything else, a script can carry a save over itself: neo.upgrade(function(from, state) ... end), where from is the version it was saved with and state its flags, vars, items, scene and the rest; return false (or why, as words) to refuse it." }),
                h("h4", { text: "The upgrade for saves before " + p.game.version }),
                h("pre.mono", { text: step ? JSON.stringify(step, null, 2) : "(none: " + (R.compareVersions(p.game.version, last.version) <= 0 ? "raise the version first" : "nothing to carry over") + ")" })) : null,
            p.release.upgrades.length ? h("details", null, h("summary", { text: "Upgrades of earlier releases (" + p.release.upgrades.length + ")" }), h("pre.mono", { text: JSON.stringify(p.release.upgrades, null, 2) })) : null,
            h("div.row", null, h("button", { text: "Mark " + p.game.version + " as released", onclick: () => {
                try {
                    R.markReleased(p, new Date().toISOString().slice(0, 10));
                    A().changed();
                    A().open({ kind: "export" });
                    A().toast("Version " + p.game.version + " is marked as released. Raise the version before the next.");
                } catch (e) { A().toast(e.message, 6000); }
            } })));

        // The exports.
        const playerFolder = h("input", { type: "file", webkitdirectory: true, multiple: true, hidden: true });
        const exeInput = h("input", { type: "file", accept: ".exe", hidden: true });
        async function playerFromAddress() {
            let base = new URL(".", root.NeoPlay.playerUrl()).href;
            let list = await (await fetch(base + "player-files.json")).json();
            // (The web site's player plays the original games' packages too: its list names the NEO player beside it.)
            if (list.flavor !== "neo" && list.neo) {
                base = new URL(list.neo, base).href;
                list = await (await fetch(base + "player-files.json")).json();
            }
            if (list.flavor !== "neo") throw new Error("the player at " + base + " is not the NEO browser client");
            const out = {};
            for (const f of list.files) {
                const r = await fetch(base + f);
                if (!r.ok) throw new Error(f + " could not be fetched from the player");
                out[f] = new Uint8Array(await r.arrayBuffer());
            }
            return out;
        }
        async function siteZip(player) {
            const img = iconPath(p) && A().files[iconPath(p)] ? await loadIcon(iconPath(p)) : null;
            const icons = {};
            if (img) for (const [file, size] of E.SITE_ICONS) icons[file] = await iconPng(img, size, size, info.background);
            const members = E.siteMembers(player, pkgBytes(), m, icons);
            PJ.download(Z.write(members), name + "-web.zip", "application/zip");
            say("Written: " + name + "-web.zip (" + members.length + " files). Put its files on any static host, or upload the ZIP to itch.io as an HTML game.");
        }
        playerFolder.addEventListener("change", () => busy("The web site", async () => {
            const out = {};
            for (const f of playerFolder.files) out[f.webkitRelativePath.split("/").slice(1).join("/")] = new Uint8Array(await f.arrayBuffer());
            playerFolder.value = "";
            await siteZip(E.neoPlayer(out));
        }));
        exeInput.addEventListener("change", () => busy("The Windows program", async () => {
            const file = exeInput.files[0];
            exeInput.value = "";
            if (!file) return;
            const exe = new Uint8Array(await file.arrayBuffer());
            const img = iconPath(p) && A().files[iconPath(p)] ? await loadIcon(iconPath(p)) : null;
            const icons = [];
            if (img) for (const size of E.WINDOWS_ICON_SIZES) icons.push({ size, png: await iconPng(img, size, size, info.background) });
            const members = E.windowsMembers(exe, pkgBytes(), m, icons);
            PJ.download(Z.write(members), name + "-windows.zip", "application/zip");
            say("Written: " + name + "-windows.zip: " + name + ".exe and " + name + ".krolpkg in a folder of their own. The program opens straight into the game.");
        }));
        async function storeZip() {
            if (!iconPath(p) || !A().files[iconPath(p)]) throw new Error("the game has no icon");
            const img = await loadIcon(iconPath(p));
            const members = [];
            for (const x of E.STORE_ICONS) members.push(["icons/" + x.file, await iconPng(img, x.w, x.h, info.background)]);
            members.push(["icons/sizes.txt", new TextEncoder().encode(E.STORE_ICONS.map((x) => x.file + "  " + x.w + "x" + x.h + "  " + x.what).join("\n") + "\n")]);
            members.push(["metadata.txt", new TextEncoder().encode(E.metadataText(m))]);
            const t = E.achievementsTable(m);
            if (t.rows.length) members.push(["achievements.json", new TextEncoder().encode(t.json)], ["achievements.csv", new TextEncoder().encode(t.csv)]);
            PJ.download(Z.write(members), name + "-store.zip", "application/zip");
            say("Written: " + name + "-store.zip: the icons at every store's size, the metadata text" + (t.rows.length ? " and the achievements table." : "."));
        }
        const pkgPath = (A().folder ? A().folder.name + "/" : "PROJECT/") + "build/" + F.packageName(p);
        const commandBox = (cmd) => h("pre.mono.command.card.nested", { text: cmd, title: "Run from the top of the krolmeister folder" });
        const android = h("div");
        const drawAndroid = () => {
            android.textContent = "";
            android.append(commandBox(E.toolCommand("android", pkgPath, { out: "build/android", keystore: p.release.android.signing })));
        };
        drawAndroid();

        const a = p.release.app, s = p.release.store;
        return {
            el: h("div.export-page", null, h("h2", { text: "Export" }),
                h("h3", { text: "Release checklist" }), listEl,
                h("h3", { text: "The app" }),
                form([
                    ["Name", text(a, "name", { placeholder: info.name + " (the title)", title: "The name under the app's icon" })],
                    ["File name", text(a, "file", { placeholder: info.file, title: "The program's and the package's file name" })],
                    ["App id", text(a, "id", { placeholder: info.id, title: "Android's application id, and a store's: com.maker.game" })],
                    ["Version code", text(a, "version_code", { number: true, placeholder: String(E.versionCode(p.game.version)), title: "A whole number that rises with each version (Android). From the version if left empty" })],
                    ["Icon", text(a, "icon", { list: "dl-pictures", placeholder: (p.game.icon || "the game's icon") + " (the game's if empty)" })],
                    ["Icon background", text(a, "icon_background", { placeholder: info.background, title: "Behind the icon where a store's picture is not square, and behind Android's icon" })],
                ]),
                h("h3", { text: "For the stores" }),
                form([
                    ["Summary", text(s, "summary", { placeholder: "one line, as a store's short description" })],
                    ["Description", text(s, "description", { area: true, rows: 4 })],
                    ["Genre", text(s, "genre", { placeholder: "as Adventure, Puzzle" })],
                    ["Content rating", text(s, "rating", { placeholder: "as Everyone" })],
                    ["Languages", text(s, "languages", { placeholder: "as English" })],
                    ["Keywords", text(s, "keywords", { placeholder: "mystery, point and click, …" })],
                    ["Website", text(s, "website")],
                    ["Contact", text(s, "contact")],
                ]),
                h("h3", { text: "Versions and old saves" }), versions,
                h("h3", { text: "Export" }), status,
                h("div.card.export-target", null, h("h4", { text: "Web site" }),
                    h("p.hint", { text: "A ZIP of the browser client (NEO alone) and the game, opening straight into it: for any static host, or for itch.io as an HTML game. The player's files come from the player page (Package page) when it serves its list, or from its folder (the web-site build)." }),
                    h("div.row", null, h("button.primary", { text: "Export web site", onclick: () => busy("The web site", async () => siteZip(await playerFromAddress())) }),
                        h("button", { text: "From the player's folder…", onclick: () => playerFolder.click() }), playerFolder)),
                h("div.card.export-target", null, h("h4", { text: "Windows" }),
                    h("p.hint", { text: "A ZIP of a folder: the Windows player (a NEO build of the Windows client, Krolmeister-X.Y.Z-windows-neo.exe) named " + name + ".exe with the game's icon and version, and " + name + ".krolpkg beside it. Choose the player program; the same is made by the command below." }),
                    h("div.row", null, h("button.primary", { text: "Export Windows program…", onclick: () => exeInput.click() }), exeInput),
                    commandBox(E.toolCommand("windows", pkgPath, { out: "build/windows" }))),
                h("div.card.export-target", null, h("h4", { text: "Android" }),
                    h("p.hint", { text: "An APK of the game alone, with its own app id, name, icon and version, made by the Android build (Gradle and the Android SDK). It is signed with the debug key unless you name your own signing file: a properties file (storeFile, storePassword, keyAlias, keyPassword) for your own keystore. Keep the keystore and its passwords safe and backed up: every later version must be signed with the same one." }),
                    form([["Your signing file", text(p.release.android, "signing", { placeholder: "empty: debug-signed; else C:/path/my-game-signing.properties", onChange: drawAndroid })]]),
                    android),
                h("div.card.export-target", null, h("h4", { text: "Store material" }),
                    h("p.hint", { text: "The icon at every store's size, the metadata text and the achievements table (for a store's achievements to be mapped to the game's ids)." }),
                    h("div.row", null, h("button", { text: "Export store material", onclick: () => busy("The store material", storeZip) }),
                        h("button.small", { text: "Metadata text", onclick: () => PJ.download(new TextEncoder().encode(E.metadataText(m)), name + "-metadata.txt", "text/plain") }),
                        h("button.small", { text: "Achievements table", disabled: !p.achievements.length, onclick: () => PJ.download(new TextEncoder().encode(E.achievementsTable(m).csv), name + "-achievements.csv", "text/csv") })),
                    h("p.hint", { text: "Screenshots are taken from the game itself: write a krolneo script that plays to each point you want and says shot NAME.png there (see tests/ of the demos), then:" }),
                    commandBox(E.toolCommand("store", pkgPath, { out: "build/store", shots: "tests/shots.txt" })))),
        };
    };
})(typeof self !== "undefined" ? self : globalThis);
