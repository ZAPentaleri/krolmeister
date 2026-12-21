// Part of the Krolmeister Project (2019-2026).
// The editor's self-test in a browser (tests/smoke.html): results written into the page's <pre id="smoke">.
(async function () {
    "use strict";
    const F = NeoFormat, A = NeoApp;
    const out = [];
    let failed = 0;
    const errors = [];
    window.addEventListener("error", (e) => errors.push(e.message));
    window.confirm = () => true;
    window.prompt = () => "smoke.lua";
    // (Each result is shown at once, so that a run cut short shows how far it came.)
    const ok = (cond, what) => { out.push((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; document.getElementById("smoke").textContent = out.join("\n") + "\nSMOKE RUNNING"; };
    const tryIt = (what, fn) => { try { fn(); ok(true, what); } catch (e) { ok(false, what + ": " + e.message); } };

    // A 2x2 PNG.
    const png = Uint8Array.from(atob("iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFklEQVR4nGP4z8DAwMDAxMDAwMDAAAANBAEAXmAc6wAAAABJRU5ErkJggg=="), (c) => c.charCodeAt(0));
    const p = F.newProject("Smoke Test");
    const start = p.scenes[0];
    start.facings = [Object.assign(F.newFacing("north"), { picture: "pictures/room.png" }), Object.assign(F.newFacing("south"), { description: "The other side." })];
    start.facings[0].places.push(Object.assign(F.newPlace("door", [10, 10, 80, 160]), { label: "Door", kind: "door", click: [{ kind: "go", scene: "hall" }] }));
    start.places.push(Object.assign(F.newPlace("lamp", [300, 40, 40, 80]), { label: "Lamp", kind: "lamp", look: "A lamp." }));
    const hall = Object.assign(F.newScene("hall"), { description: "A hall.", back: "start" });
    hall.places.push(Object.assign(F.newPlace("box", [100, 100, 60, 60]), {
        label: "Box", kind: "box",
        when: { any: false, terms: [{ kind: "flag", name: "box_open", is: false }] },
        click: Object.keys(F.STEPS).filter((k) => k !== "if").map((kind) => ({ kind }))
            .concat([{ kind: "if", when: { any: true, terms: Object.keys(F.TERMS).map((kind) => ({ kind, is: true })) }, then: [{ kind: "say", text: "Hm." }] }]),
        uses: [{ item: "key", steps: [{ kind: "flag", name: "box_open", value: true }] }],
    }));
    p.scenes.push(hall);
    p.items.push(Object.assign(F.newItem("key"), { name: "Key", icon: "key", combine: [{ with: "key", steps: [] }] }));
    p.characters.push(Object.assign(F.newCharacter("ada"), { name: "Ada" }));
    const conv = F.newConversation("ada");
    conv.with = "ada";
    conv.nodes[0].say.push({ who: "", text: "Hello." });
    conv.nodes[0].replies.push(Object.assign(F.newReply(), { text: "Bye.", done: true }), Object.assign(F.newReply(), { text: "More?", go: "more" }));
    conv.nodes.push(Object.assign(F.newNode("more"), { say: [{ who: "ada", text: "More." }], go: "hello" }));
    p.conversations.push(conv);
    for (const kind of F.PUZZLE_KINDS) {
        const z = F.newPuzzle("pz_" + kind, kind);
        z.answer = "12"; z.pieces = [{ id: "a", label: "A" }, { id: "b", label: "B" }]; z.order_answer = ["a", "b"];
        z.left = ["x"]; z.right = ["y"]; z.pairs = [{ left: "x", right: "y" }]; z.buttons = ["red", "blue"]; z.sequence = ["red"];
        z.draw_lua = "draw.fill(0, 0, 10, 10, \"red\")";
        z.on_solve = [{ kind: "win", text: "Done." }];
        p.puzzles.push(z);
    }
    p.flags.push({ name: "box_open", initial: false, note: "" });
    p.vars.push({ name: "coins", initial: 3, note: "" });
    p.journal.push({ id: "entry", text: "Noted." });
    p.tasks.push({ id: "task", text: "Do it." });
    p.hints.push({ text: "Look around.", when: F.newCondition() });
    p.handlers.push({ name: "handler", steps: [{ kind: "say", text: "Tick." }] });
    const files = { "pictures/room.png": png, "scripts/game.lua": new TextEncoder().encode("-- smoke\nneo.on('x', function() end)\n") };

    tryIt("load a project", () => A.load({ project: F.normalize(p), files }, null));
    const pages = [{ kind: "game" }, { kind: "map" }, { kind: "scene", id: "start" }, { kind: "scene", id: "hall" }, { kind: "item", id: "key" },
        { kind: "character", id: "ada" }, { kind: "conversation", id: "ada" }, ...F.PUZZLE_KINDS.map((k) => ({ kind: "puzzle", id: "pz_" + k })),
        { kind: "flags" }, { kind: "journal" }, { kind: "hints" }, { kind: "handlers" }, { kind: "script", id: "scripts/game.lua" },
        { kind: "generated" }, { kind: "assets" }, { kind: "package" }, { kind: "scene", id: "hall", place: "box" }];
    for (const pg of pages) tryIt("open " + pg.kind + (pg.id ? " " + pg.id : ""), () => A.open(pg));
    // (The release pages: the credits with a section, an achievement made and opened, the Export page.)
    for (const pg of [{ kind: "credits" }, { kind: "achievements" }, { kind: "export" }]) tryIt("open " + pg.kind, () => A.open(pg));
    tryIt("a credits section and an achievement", () => {
        A.project.credits.on = true;
        A.project.credits.sections.push(NeoRelease.newSection("music"));
        A.open({ kind: "credits" });
        NeoRelease.addAchievement();
    });
    ok(A.current && A.current.kind === "achievement" && A.project.achievements.length === 1, "an achievement was made and its page opened");
    ok(!!document.querySelector(".checklist") || (A.open({ kind: "export" }), !!document.querySelector(".checklist")), "the Export page shows the release checklist");

    // The scene editor: a rectangle dragged, a polygon clicked, a place moved.
    A.open({ kind: "scene", id: "start", facing: "north" });
    const se = A.page;
    await new Promise((r) => requestAnimationFrame(r));
    tryIt("draw the scene", () => se.draw());
    const c = se.canvas;
    const r = c.getBoundingClientRect();
    const ev = (type, x, y) => c.dispatchEvent(new PointerEvent(type, { clientX: r.left + x * se.zoom, clientY: r.top + y * se.zoom, pointerId: 1, bubbles: true }));
    const before = se.facing().places.length;
    se.tool = "rect";
    tryIt("drag a rectangle", () => { ev("pointerdown", 200, 200); ev("pointermove", 260, 250); ev("pointerup", 260, 250); });
    ok(se.facing().places.length === before + 1, "the rectangle became a place");
    se.tool = "poly";
    tryIt("click a polygon", () => { ev("pointerdown", 400, 100); ev("pointerdown", 450, 100); ev("pointerdown", 450, 150); ev("pointerdown", 400, 100); });
    const last = se.facing().places[se.facing().places.length - 1];
    ok(last.poly && last.poly.length === 6, "the polygon became a place with three corners");
    se.tool = "select";
    const door = se.facing().places[0];
    tryIt("move a place", () => { ev("pointerdown", 50, 100); ev("pointermove", 60, 110); ev("pointerup", 60, 110); });
    ok(door.rect[0] === 20 && door.rect[1] === 20, "the door moved by the drag (" + door.rect.join(",") + ")");

    // The Lua editor: slips found, completion offered, find and replace.
    A.open({ kind: "script", id: "scripts/game.lua" });
    const ed = A.page.editor;
    ed.setValue("if neo.flag.x then\n  neo.jo");
    ok(ed.problems.length === 1 && /'if' is not closed/.test(ed.problems[0].text), "an unclosed block is found");
    ed.ta.focus();
    ed.ta.setSelectionRange(ed.ta.value.length, ed.ta.value.length);
    ed.suggest(true);
    ok(!ed.pop.hidden && [...ed.pop.children].some((li) => li.dataset.name === "neo.journal.add"), "completion offers neo.journal.add");
    ed.accept([...ed.pop.children].find((li) => li.dataset.name === "neo.journal.add"));
    ok(ed.value().endsWith("neo.journal.add("), "completion is put in (" + JSON.stringify(ed.value().slice(-20)) + ")");
    ed.setValue("a = 1\nb = a\n");
    ed.findIn.value = "a"; ed.replIn.value = "z"; ed.caseBox.checked = true;
    ed.replaceAll();
    ok(ed.value() === "z = 1\nb = z\n", "replace all (" + JSON.stringify(ed.value()) + ")");
    ok(ed.hl.querySelector(".t-number") != null, "numbers are highlighted");

    // Undo.
    const title = A.project.game.title;
    A.project.game.title = "Changed";
    A.changed();
    await new Promise((r) => setTimeout(r, 700));
    A.undoStep();
    ok(A.project.game.title === title, "undo brings the title back");

    // Checks and the package.
    const problems = A.check();
    out.push("     checks: " + problems.length + " (" + problems.filter((x) => x.level === "error").map((x) => x.text).slice(0, 3).join(" | ") + ")");
    const bytes = NeoProject.packageBytes(A.project, A.files);
    const back = await NeoZip.read(bytes);
    ok(back[0][0] === "manifest.json" && back.some(([n]) => n === "game.lua") && back.some(([n]) => n === "pictures/room.png"), "the package holds the manifest, the script and the picture");
    ok(NeoLua.check(F.compileLua(A.project)).length === 0, "the generated script is well formed");
    const zip = NeoProject.projectZip(A.project, A.files);
    const again = await NeoProject.readZip(new File([zip], "smoke.zip"));
    ok(again.project.scenes.length === A.project.scenes.length && again.files["pictures/room.png"].length === png.length, "the project ZIP opens again the same");

    // Try: the puzzle page's button hands a trial package of that puzzle to the player.
    A.project.game.levels = "easy | Easy\nhard | Hard";
    A.project.game.access.easier_puzzles = true;
    let handed = null;
    const realPlay = NeoPlay.play;
    NeoPlay.play = (bytes, name) => { handed = { bytes, name }; };
    A.open({ kind: "puzzle", id: "pz_code" });
    const tryButton = [...document.querySelectorAll("#work button")].find((b) => b.textContent === "Try it");
    const levelBox = document.querySelector("#work .try-row select");
    const easierBox = document.querySelector("#work .try-row input[type=checkbox]");
    ok(tryButton && levelBox && levelBox.options.length === 2 && easierBox, "the puzzle page has Try, the level and Easier");
    if (levelBox) { levelBox.value = "hard"; levelBox.dispatchEvent(new Event("change")); }
    if (easierBox) { easierBox.checked = true; easierBox.dispatchEvent(new Event("change")); }
    const grayBox = document.querySelector("#work .try-row input.try-graybox");
    if (grayBox) { grayBox.checked = true; grayBox.dispatchEvent(new Event("change")); }
    if (tryButton) tryButton.click();
    NeoPlay.play = realPlay;
    ok(handed && handed.name === "smoke-test-try-pz_code.krolpkg", "Try hands a trial package to the player (" + (handed && handed.name) + ")");
    if (handed) {
        const tm = await NeoZip.read(handed.bytes);
        const man = JSON.parse(F.text(tm[0][1]));
        const lua = F.text(tm.find(([n]) => n === "game.lua")[1]);
        ok(man.start === "try-puzzle" && man.difficulty.default === "hard" && /neo\.option\("easier_puzzles", true\)/.test(lua) && /PUZZLES\["pz_code"\]\(\)\nend/.test(lua), "the trial opens pz_code at hard, with Easier on");
        ok(man.graybox === true && !man.sketch_only, "the trial is outlined (graybox) as asked, not sketched");
    }

    // Progression: the chart drawn, and a click on a box opens it.
    tryIt("open the progression", () => A.open({ kind: "progress" }));
    await new Promise((r) => requestAnimationFrame(r));
    const pboxes = document.querySelectorAll("#work .progress-box");
    ok(pboxes.length > 5 && document.querySelector("#work .progress-box[data-id='scene:hall']"), "the progression draws its boxes (" + pboxes.length + ")");
    ok(document.querySelectorAll("#work .progress-problems li").length > 0, "the progression lists its marks");
    const hallBox = document.querySelector("#work .progress-box[data-id='scene:hall'] rect");
    if (hallBox) {
        const br = hallBox.getBoundingClientRect();
        const pev = (type, el) => el.dispatchEvent(new PointerEvent(type, { clientX: br.left + 5, clientY: br.top + 5, pointerId: 2, bubbles: true }));
        const svgEl = document.querySelector("#work .progress-svg");
        pev("pointerdown", hallBox); pev("pointerup", svgEl);
    }
    ok(A.current && A.current.kind === "scene" && A.current.id === "hall", "a click on a box opens it (" + JSON.stringify(A.current) + ")");


    // The puzzle layout view: parts dragged and resized, a look for a state, decor and a spot added, a picture warped.
    A.open({ kind: "puzzle", id: "pz_code" });
    await new Promise((r) => setTimeout(r, 50));
    const lv = A.page.el.querySelector(".layout-view") && document.querySelector(".layout-canvas");
    ok(!!lv, "the puzzle page has the layout view");
    const pzc = A.find("puzzle", "pz_code");
    // (The view object, reached through its canvas's events: a drag on up:1 of the code puzzle.)
    const lc = document.querySelector("#work .layout-canvas");
    const zoomOf = lc.width / (A.project.game.scene[0]);
    // (Where a point of the puzzle is on the screen, as the canvas is drawn now.)
    const lev = (type, x, y) => {
        const lr = lc.getBoundingClientRect(), zm = lc.width / A.project.game.scene[0];
        lc.dispatchEvent(new PointerEvent(type, { clientX: lr.left + x * zm * (lr.width / lc.width), clientY: lr.top + y * zm * (lr.height / lc.height), pointerId: 3, bubbles: true }));
    };
    const up1 = NeoKit.layout(pzc, 1280, 720).find((q) => q.id === "up:1");
    tryIt("drag a part", () => { lev("pointerdown", up1.x + 20, up1.y + 10); lev("pointermove", up1.x + 60, up1.y + 50); lev("pointerup", up1.x + 60, up1.y + 50); });
    ok(!!pzc.layout["up:1"] && Math.abs(pzc.layout["up:1"].x - (up1.x + 40)) <= 2 && Math.abs(pzc.layout["up:1"].y - (up1.y + 40)) <= 2, "the drag moved the part in the puzzle's layout (" + JSON.stringify(pzc.layout["up:1"]) + ")");
    const o1 = pzc.layout["up:1"] || (pzc.layout["up:1"] = { x: up1.x, y: up1.y, w: up1.w, h: up1.h });
    tryIt("resize a part by its corner", () => { lev("pointerdown", o1.x + o1.w, o1.y + o1.h); lev("pointermove", o1.x + o1.w + 30, o1.y + o1.h + 20); lev("pointerup", o1.x + o1.w + 30, o1.y + o1.h + 20); });
    ok(Math.abs(o1.w - (up1.w + 30)) <= 2 && Math.abs(o1.h - (up1.h + 20)) <= 2, "the corner resized the part (" + o1.w + "x" + o1.h + ")");
    const stateBox = document.querySelector("#work .layout-top select");
    stateBox.value = "pressed"; stateBox.dispatchEvent(new Event("change"));
    const lookHead = [...document.querySelectorAll("#work .layout-side h3")].find((x) => /pressed/.test(x.textContent));
    const lookColor = lookHead && [...lookHead.nextElementSibling.querySelectorAll("input")].find((i) => i.getAttribute("list") === "dl-colors");
    if (lookColor) { lookColor.value = "red"; lookColor.dispatchEvent(new Event("input")); }
    ok(pzc.layout["up:1"].looks && pzc.layout["up:1"].looks.pressed && pzc.layout["up:1"].looks.pressed.color === "red", "a look set for the pressed state");
    const btn = (label) => [...document.querySelectorAll("#work .layout-top button")].find((b) => b.textContent === label);
    tryIt("add decor and a spot", () => { btn("+ decor").click(); btn("+ spot").click(); });
    ok(pzc.decor.length === 1 && pzc.spots.length === 1, "decor and a spot added");
    // A picture warped by its handles.
    pzc.decor[0].picture = "pictures/room.png";
    const d0 = pzc.decor[0];
    const sel = document.querySelector("#work .layout-side select");
    sel.value = "decor|" + d0.id; sel.dispatchEvent(new Event("change"));
    btn("Warp").click();
    const hs = NeoDraw.handles([d0.x, d0.y, d0.w, d0.h], {}, "warp", 24 / zoomOf);
    const rot = hs.find((x) => x.kind === "rot"), sxh = hs.find((x) => x.kind === "sx");
    tryIt("turn a picture by its handle", () => { lev("pointerdown", rot.x, rot.y); lev("pointermove", d0.x + d0.w + 80, d0.y + d0.h / 2); lev("pointerup", d0.x + d0.w + 80, d0.y + d0.h / 2); });
    ok(d0.warp && Math.abs(d0.warp.rotate - 90) < 1, "the turning handle turned it (" + JSON.stringify(d0.warp) + ")");
    d0.warp = null;
    tryIt("stretch a picture by its handle", () => { lev("pointerdown", sxh.x, sxh.y); lev("pointermove", d0.x + d0.w * 1.5, sxh.y); lev("pointerup", d0.x + d0.w * 1.5, sxh.y); });
    ok(d0.warp && Math.abs(d0.warp.sx - 2) < 0.05, "the side handle stretched it (" + JSON.stringify(d0.warp) + ")");
    btn("Corners").click();
    const qh = NeoDraw.handles([d0.x, d0.y, d0.w, d0.h], d0.warp, "corners", 1)[0];
    tryIt("drag a free corner", () => { lev("pointerdown", qh.x, qh.y); lev("pointermove", qh.x - 10, qh.y - 10); lev("pointerup", qh.x - 10, qh.y - 10); });
    ok(NeoKit.isQuad(d0.warp) && Math.abs(d0.warp.quad[0] - (Math.round(qh.x) - 10)) <= 2, "the corner moved freely (" + JSON.stringify(d0.warp.quad) + ")");
    ok(NeoLua.check(F.compileLua(A.project)).length === 0, "the changed puzzle compiles well formed");

    // The puzzle's layers: a layer added, locked (its parts no longer picked), hidden.
    [...document.querySelectorAll("#work .layout-side .tabs button")].find((b) => b.textContent === "Layers").click();
    const addLayer = [...document.querySelectorAll("#work .layers-panel button")].find((b) => b.textContent === "+ layer");
    tryIt("add a puzzle layer", () => addLayer.click());
    ok(pzc.layers.length === 3 && pzc.layers[2].id === "layer", "the defaults became the puzzle's own, with the new layer on top (" + pzc.layers.map((l) => l.id).join(",") + ")");
    const partsRow = document.querySelector("#work .layer-row[data-layer='parts']");
    const lockBtn = partsRow && [...partsRow.querySelectorAll("button")].find((b) => /lock/.test(b.textContent));
    if (lockBtn) lockBtn.click();
    ok(pzc.layers[1].locked === true, "the parts layer locked");
    const tryBtn = NeoKit.layout(pzc, 1280, 720).find((q) => q.id === "try");
    const beforeTry = JSON.stringify(pzc.layout.try || null);
    lev("pointerdown", tryBtn.x + 5, tryBtn.y + 5); lev("pointermove", tryBtn.x + 50, tryBtn.y + 50); lev("pointerup", tryBtn.x + 50, tryBtn.y + 50);
    ok(JSON.stringify(pzc.layout.try || null) === beforeTry, "a part on a locked layer is not moved");
    const eye = document.querySelector("#work .layer-row[data-layer='layer'] input[type=checkbox]");
    if (eye) { eye.checked = false; eye.dispatchEvent(new Event("change")); }
    ok(pzc.layers[2].visible === false, "a layer hidden");
    ok(/layers = \{[\s\S]*id = "parts"[\s\S]*id = "layer", visible = false/.test(F.compileLua(A.project)), "the layers reach the script (the lock stays the editor's)");

    // A scene's layers: a new layer, chosen for new places, and a place drawn there.
    A.open({ kind: "scene", id: "hall" });
    await new Promise((r) => setTimeout(r, 50));
    const hallScene = A.find("scene", "hall");
    const sAdd = [...document.querySelectorAll("#work .layers-panel button")].find((b) => b.textContent === "+ layer");
    tryIt("add a scene layer", () => sAdd.click());
    const useBtn = [...document.querySelectorAll("#work .layer-row[data-layer='layer'] button")].find((b) => b.textContent === "use");
    if (useBtn) useBtn.click();
    const hse = A.page;
    hse.tool = "rect";
    const hc = hse.canvas, hr = hc.getBoundingClientRect();
    const hev = (type, x, y) => hc.dispatchEvent(new PointerEvent(type, { clientX: hr.left + x * hse.zoom, clientY: hr.top + y * hse.zoom, pointerId: 1, bubbles: true }));
    hev("pointerdown", 500, 300); hev("pointermove", 560, 360); hev("pointerup", 560, 360);
    const newPlace = hallScene.places[hallScene.places.length - 1];
    ok(newPlace.layer === "layer" && hallScene.layers.length === 3, "a new place goes on the layer chosen for new things (" + newPlace.layer + ")");
    ok(/neo\.scene\("hall"[\s\S]*layers = \{/.test(F.compileLua(A.project)), "the scene's layers reach the script");

    // Play: graybox and sketch only passed to the player.
    let handedPlay = null;
    const realPlay2 = NeoPlay.play;
    NeoPlay.play = (bytes, name) => { handedPlay = { bytes, name }; };
    document.getElementById("btnGraybox").click();
    document.getElementById("btnSketch").click();
    window.confirm = () => true;
    A.play();
    document.getElementById("btnGraybox").click();
    document.getElementById("btnSketch").click();
    NeoPlay.play = realPlay2;
    if (handedPlay) {
        const pm = JSON.parse(F.text((await NeoZip.read(handedPlay.bytes))[0][1]));
        ok(pm.graybox === true && pm.sketch_only === true, "Play hands the player a package with graybox and sketch only");
    } else ok(false, "Play handed nothing");
    ok(!A.playView.graybox && !A.playView.sketch_only, "the Play buttons turn off again");

    // The kit's options panel: a page for every preset of the kept schema, then a schema of every type, edited.
    const KP = NeoKitPanel;
    for (const name of KP.presetNames().filter((n) => F.isPresetKind(n))) {
        A.project.puzzles.push(F.newPuzzle("kit_" + name, name));
        A.open({ kind: "puzzle", id: "kit_" + name });
        const panel = document.querySelector(".kit-panel");
        ok(!!panel && panel.querySelectorAll("tr[data-option]").length === KP.options(name).length, "the " + name + " preset's page has its options panel (" + KP.options(name).length + " options)");
    }
    // The base view: a make puzzle's lists, an entry edited by its kind's schema; a preset detached (the engine's part
    // stood in for).
    {
        const KB = NeoKitBase;
        const mz = Object.assign(F.newPuzzle("kit_make", "make"), { base: { structures: [{ kind: "grid", rows: 2, cols: 2 }], takes: [{ take: "press", parts: "cell:*" }], goals: [{ kind: "values", parts: { "cell:1:1": 1 } }] } });
        A.project.puzzles.push(mz);
        A.open({ kind: "puzzle", id: "kit_make" });
        const view = document.querySelector(".kit-base");
        ok(!!view && ["structures", "takes", "effects", "goals", "answers", "runners", "services", "parts", "rules", "other"].every((k) => view.querySelector(".kit-base-list[data-key='" + k + "']")), "a make puzzle's page shows the base as lists");
        const sec = view.querySelector(".kit-base-list[data-key='structures']");
        [...sec.querySelectorAll("button")].find((b) => b.textContent === "Edit").click();
        const rows = document.querySelector(".kit-base-list[data-key='structures'] .kit-panel input[data-option='rows'], .kit-base-list[data-key='structures'] .kit-panel textarea[data-option='rows']");
        ok(!!rows && KP.kindOptions("structure", "grid").some((o) => o.id === "rows"), "an entry opens in the inspector of its kind's schema");
        if (rows) { rows.value = "3"; rows.dispatchEvent(new Event("input")); }
        ok(mz.base.structures[0].rows === 3, "a value typed in the inspector is kept in the base, as its type");
        const lua = F.compileLua(A.project);
        ok(/neo\.puzzle\.make\(KIT_BASE\(/.test(lua) && /rows = 3/.test(lua), "the make puzzle is written over its base");
        const pz = F.newPuzzle("kit_detach", "toggles");
        A.project.puzzles.push(pz);
        A.open({ kind: "puzzle", id: "kit_detach" });
        const detach = [...document.querySelectorAll("button")].find((b) => b.textContent === "Detach to base");
        ok(!!detach, "a preset puzzle's page has Detach to base");
        const realIn = KB.inPlayer, realConfirm = window.confirm;
        let asked = "";
        window.confirm = (q) => { asked = q; return true; };
        KB.inPlayer = (z) => Promise.resolve({ "": { functions: [], def: { structures: [{ kind: "code_board" }], check: "try" } } });
        detach.click();
        await new Promise((r) => setTimeout(r, 50));
        KB.inPlayer = realIn;
        window.confirm = realConfirm;
        ok(/one way/.test(asked) && pz.kind === "make" && pz.base.check === "try" && pz.detached.preset === "toggles" && !!document.querySelector(".kit-base"), "detaching warns, then the puzzle is a make puzzle on its base page");
    }
    const keptSchema = KP.schema;
    KP.load({ presets: { probe: { schema: [
        { id: "count", type: "int", default: 3, min: 1, max: 9, by_level: true, group: "Board", label: "Pieces" },
        { id: "wrap", type: "bool", default: false, group: "Board" },
        { id: "mode", type: "choice", default: "swap", choices: ["swap", "slide"], by_level: true },
        { id: "order", type: "list", default: ["a", "b"] },
        { id: "target", type: "part", group: "Parts" }, { id: "art", type: "picture", group: "Parts" }, { id: "ding", type: "sound", group: "Parts" },
        { id: "board", type: "grid", group: "Shapes" }, { id: "score", type: "function", form: "number", default: 0 }, { id: "odd", type: "shape" }] } },
        option_types: ["int", "bool", "choice", "list", "part", "picture", "sound", "grid", "function"], events: [] });
    A.project.game.levels = "easy | Easy\nhard | Hard";
    const kz = Object.assign(F.newPuzzle("kit_probe", "probe"), { layout: { "lever:1": { x: 10 } } });
    A.project.puzzles.push(kz);
    A.open({ kind: "puzzle", id: "kit_probe" });
    const kitPanel = document.querySelector(".kit-panel");
    ok(!!kitPanel && [...kitPanel.querySelectorAll("table.kit-options")].map((t) => t.dataset.group).join("|") === "Board|Options|Parts|Shapes", "the panel groups the options as the schema does");
    const kitKind = [...document.querySelectorAll(".form select")].find((s) => [...s.options].some((o) => o.value === "probe"));
    ok(!!kitKind && kitKind.value === "probe", "the preset is among the puzzle kinds");
    const fieldOf = (id) => kitPanel.querySelector("tr[data-option='" + id + "'] td:nth-child(2) .kit-field");
    const typeIn = (el, v) => { el.value = v; el.dispatchEvent(new Event("input")); };
    typeIn(fieldOf("count"), "7");
    typeIn(fieldOf("order"), "c, d, 3");
    typeIn(fieldOf("board"), "[\"#.\", \".#\"]");
    typeIn(fieldOf("odd"), "{\"r\": 2}");
    typeIn(fieldOf("score"), "5");
    const wrapSel = fieldOf("wrap");
    wrapSel.value = [...wrapSel.options].find((o) => o.text === "yes").value; wrapSel.dispatchEvent(new Event("change"));
    ok(kz.kit.count === 7 && kz.kit.wrap === true && JSON.stringify(kz.kit.order) === "[\"c\",\"d\",3]" && kz.kit.board[1] === ".#" && kz.kit.odd.r === 2 && kz.kit.score === 5,
        "typed values are kept as their types (" + JSON.stringify(kz.kit) + ")");
    typeIn(fieldOf("count"), "12");
    ok(fieldOf("count").classList.contains("bad") && kz.kit.count === 7, "a value over the maximum is marked and not kept");
    typeIn(fieldOf("count"), "");
    ok(!("count" in kz.kit), "a blank field goes back to the default");
    const hardCell = kitPanel.querySelector("tr[data-option='count'] td.kit-level:nth-child(4) input");
    const easierCell = kitPanel.querySelector("tr[data-option='mode'] td.kit-level:nth-child(5) input");
    ok(!!hardCell && !!easierCell && !kitPanel.querySelector("tr[data-option='wrap'] td.kit-level input"), "options by level have a cell for each level and Easier; others none");
    typeIn(hardCell, "9");
    typeIn(easierCell, "slide");
    ok(kz.levels.hard && kz.levels.hard.count === 9 && kz.easier.mode === "slide", "level and Easier cells keep their values");
    const partBox = fieldOf("target");
    const partList = document.getElementById(partBox.getAttribute("list"));
    ok(!!partList && [...partList.options].some((o) => o.value === "lever:1") && [...partList.options].some((o) => o.value === "leave"), "the part picker offers the puzzle's parts");
    const artRow = kitPanel.querySelector("tr[data-option='art']");
    artRow.querySelector("button").click();
    const thumb = artRow.querySelector(".kit-picture[title='pictures/room.png']");
    ok(!!thumb, "the picture picker shows the game's pictures");
    if (thumb) thumb.click();
    ok(kz.kit.art === "pictures/room.png" && fieldOf("art").value === "pictures/room.png", "a picture picked is kept");
    ok(fieldOf("ding").getAttribute("list") === "dl-sounds", "a sound offers the game's sounds");
    const kitLua = F.compileLua(A.project);
    ok(NeoLua.check(kitLua).length === 0 && /neo\.puzzle\.probe\(\{/.test(kitLua) && /art = "pictures\/room\.png"/.test(kitLua) && /hard = \{ count = 9 \}/.test(kitLua), "the preset puzzle compiles with its options");
    A.project.puzzles = A.project.puzzles.filter((z) => !/^kit_/.test(z.id));
    KP.schema = keptSchema;

    // The Puzzle types page: in the tree, searched, a type opened with every option, Use and Try.
    const KB = NeoKitBrowser;
    const typesHead = [...document.querySelectorAll("#tree .tree-head")].find((x) => /Puzzle types/.test(x.textContent));
    ok(!!typesHead, "the tree has Puzzle types");
    if (typesHead) typesHead.click();
    const typeSearch = document.querySelector("#work .type-search");
    ok(!!typeSearch && document.querySelectorAll("#work .type-item[data-type]").length === KB.names().length, "the page lists every type (" + document.querySelectorAll("#work .type-item[data-type]").length + ")");
    if (typeSearch) { typeSearch.value = "turn"; typeSearch.dispatchEvent(new Event("input")); }
    const turned = [...document.querySelectorAll("#work .type-item[data-type]")].map((x) => x.getAttribute("data-type"));
    ok(turned.includes("dials") && turned.length < KB.names().length, "a search by what the player does narrows the list (turn: " + turned.join(", ") + ")");
    const typeFam = document.querySelector("#work .type-family");
    if (typeSearch) { typeSearch.value = ""; typeSearch.dispatchEvent(new Event("input")); }
    if (typeFam) { typeFam.value = "mazes"; typeFam.dispatchEvent(new Event("change")); }
    ok([...document.querySelectorAll("#work .type-item[data-type]")].every((x) => KB.info(x.getAttribute("data-type")).family === "mazes"), "a family narrows the list");
    if (typeFam) { typeFam.value = ""; typeFam.dispatchEvent(new Event("change")); }
    const dialsItem = document.querySelector("#work .type-item[data-type='keypad']");
    if (dialsItem) dialsItem.click();
    const typeDetail = document.querySelector("#work .type-detail[data-type='keypad']");
    ok(!!typeDetail && typeDetail.querySelectorAll("tr[data-option]").length === KB.info("keypad").groups.reduce((n, g) => n + g.options.length, 0)
        && !!typeDetail.querySelector(".type-preview") && typeDetail.querySelectorAll(".type-examples li").length > 0 && !!typeDetail.querySelector(".type-levels"),
        "a type opened shows its words, preview, examples, every option and its levels");
    const generalLink = typeDetail && typeDetail.querySelector(".type-general-links a");
    if (generalLink) generalLink.click();
    ok(!!document.querySelector("#work .type-detail[data-general] .type-general.on"), "a type links to what every puzzle shares");
    document.querySelector("#work .type-item[data-type='keypad']").click();
    let typeHanded = null;
    const realPlay3 = NeoPlay.play;
    NeoPlay.play = (bytes, name) => { typeHanded = { bytes, name }; };
    const puzzlesBefore = A.project.puzzles.length;
    document.querySelector("#work .type-try").click();
    NeoPlay.play = realPlay3;
    ok(typeHanded && /-try-keypad\.krolpkg$/.test(typeHanded.name) && A.project.puzzles.length === puzzlesBefore, "Try it hands the starting example to the player, the project left alone (" + (typeHanded && typeHanded.name) + ")");
    document.querySelector("#work .type-use").click();
    const used = A.project.puzzles[A.project.puzzles.length - 1];
    ok(A.project.puzzles.length === puzzlesBefore + 1 && used.kind === "keypad" && A.current.kind === "puzzle" && A.current.id === used.id
        && !F.validate(A.project, A.files).some((x) => x.level === "error" && x.where && x.where.id === used.id), "Use this type makes a clean puzzle from the starting example and opens it");
    const browse = document.querySelector("#work .browse-types");
    if (browse) browse.click();
    const chooseButton = document.querySelector("#work .type-detail[data-type='keypad']") && [...document.querySelectorAll("#work .type-item[data-type]")].find((x) => x.getAttribute("data-type") === "dials");
    if (chooseButton) chooseButton.click();
    const choose = document.querySelector("#work .type-choose");
    if (choose) choose.click();
    ok(!!browse && used.kind === "dials" && A.current.id === used.id, "a puzzle's Kind opens the page at its type, and a type can be chosen for it");
    A.project.puzzles = A.project.puzzles.filter((z) => z !== used);

    // Knowledge, documents and the clue board: the pages open, a spot drawn on a page, cards added and linked, the
    // board's checks shown, and the writer's view written.
    {
        const kp = A.project;
        kp.knowledge.notebook = true;
        kp.knowledge.facts.push(Object.assign(NeoKnowledge.newFact("fa"), { text: "A fact." }), Object.assign(NeoKnowledge.newFact("fb"), { text: "Another." }));
        kp.knowledge.deductions.push(Object.assign(NeoKnowledge.newDeduction("dd"), { from: ["fa", "fb"], text: "Both." }));
        kp.documents.push(Object.assign(NeoKnowledge.newDocument("letter"), { title: "A letter" }));
        kp.documents[0].pages[0].text = "Dear you.";
        A.refreshTree();
        tryIt("open the knowledge page", () => A.open({ kind: "knowledge" }));
        ok(!!document.querySelector("#work input[list='dl-facts']") || document.querySelectorAll("#work .list-table tr").length >= 3, "the knowledge page lists the facts and deductions");
        tryIt("open the documents page", () => A.open({ kind: "documents" }));
        tryIt("open a document", () => A.open({ kind: "documents", id: "letter" }));
        const canvas = document.querySelector("#work .doc-canvas");
        if (canvas) {
            const r = canvas.getBoundingClientRect();
            canvas.dispatchEvent(new MouseEvent("mousedown", { clientX: r.left + 20, clientY: r.top + 20, bubbles: true }));
            window.dispatchEvent(new MouseEvent("mousemove", { clientX: r.left + 120, clientY: r.top + 70, bubbles: true }));
            window.dispatchEvent(new MouseEvent("mouseup", { clientX: r.left + 120, clientY: r.top + 70, bubbles: true }));
        }
        ok(!!canvas && kp.documents[0].pages[0].spots.length === 1 && kp.documents[0].pages[0].spots[0].rect[2] > 8, "a spot is drawn on a document's page by dragging");
        tryIt("open the clue board", () => A.open({ kind: "board" }));
        const add = document.querySelector("#work .scene-top select");
        for (const type of ["truth", "suspect", "clue"]) { add.value = type; add.dispatchEvent(new Event("change")); }
        const b = NeoBoard.read(A.files);
        ok(b && b.cards.length === 3 && b.cards.map((c) => c.type).join() === "truth,suspect,clue", "cards are added to the board and kept in clue-board.json");
        const cards = [...document.querySelectorAll("#work .board-card")];
        const linkButton = [...document.querySelectorAll("#work .scene-top button")].find((x) => /^Link/.test(x.textContent));
        cards[2].dispatchEvent(new MouseEvent("mousedown", { bubbles: true }));
        window.dispatchEvent(new MouseEvent("mouseup", { bubbles: true }));
        [...document.querySelectorAll("#work .scene-top button")].find((x) => /^Link/.test(x.textContent)).click();
        document.querySelectorAll("#work .board-card")[0].dispatchEvent(new MouseEvent("mousedown", { bubbles: true }));
        ok(!!linkButton && NeoBoard.read(A.files).links.length === 1, "two cards are linked");
        ok(document.querySelectorAll("#work .problems-list li").length > 0 && F.validate(A.project, A.files).some((x) => /^Clue board: /.test(x.text)), "the board's checks show on the board and among the project's");
        let opened = null;
        const realOpen = window.open;
        window.open = (url) => { opened = url; return {}; };
        [...document.querySelectorAll("#work .scene-top button")].find((x) => /Writer/.test(x.textContent)).click();
        window.open = realOpen;
        ok(!!opened, "the writer's view opens");
        tryIt("the progression chart with the board's clues", () => A.open({ kind: "progress" }));
        delete A.files[NeoBoard.FILE];
    }

    // Cutscenes and schedules: the timeline opens, a track of every kind is added, a key dragged along its lane and
    // keyed at the playhead, the stage drawn as it plays; the schedules view opens, a person added, a slot made by a
    // double-click and dragged later, the answer to where everyone is shown; both compile into the manifest.
    {
        const pt = (el, x, y) => { const r = el.getBoundingClientRect(); return { clientX: r.left + x * r.width / el.width, clientY: r.top + y * r.height / el.height, bubbles: true, pointerId: 1 }; };
        const press = (el, a, b, two) => {
            el.dispatchEvent(new PointerEvent("pointerdown", pt(el, a[0], a[1])));
            el.dispatchEvent(new PointerEvent("pointermove", pt(el, b[0], b[1])));
            el.dispatchEvent(new PointerEvent("pointerup", pt(el, b[0], b[1])));
            if (two) el.dispatchEvent(new MouseEvent("dblclick", pt(el, b[0], b[1])));
        };
        tryIt("add a cutscene", () => NeoCutsceneEditor.add());
        const cut = A.project.cutscenes[A.project.cutscenes.length - 1];
        ok(!!cut && A.current.kind === "cutscene" && !!document.querySelector("#work .cut-stage"), "the cutscene editor opens");
        const pg = A.page;
        tryIt("a track of every kind is added", () => { for (const k of ["picture", "shape", "text", "film", "place", "camera", "sound", "music", "layer", "flags", "steps", "wait"]) pg.addTrack(k); });
        ok(cut.tracks.length >= 14 && cut.tracks[0].kind === "camera", "every kind of track is on the timeline, the camera first");
        pg.layout();
        const tr = cut.tracks.find((t) => t.kind === "shape");
        const key = tr.keys[0];
        const row = cut.tracks.indexOf(tr) * 30 + 15;
        press(pg.lanes, [pg.xOf(key.at), row], [pg.xOf(key.at) + 160, row]);
        ok(key.at >= 900, "a key is dragged along its lane, snapped (" + key.at + " ms)");
        pg.seek(2000);
        tryIt("a key at the playhead", () => pg.addKeyAt(tr, 2000));
        tr.keys[tr.keys.length - 1].x = 500; tr.keys[tr.keys.length - 1].path = [300, 100];
        tryIt("the stage drawn at times, the path and the side forms with it", () => { for (const t of [0, 500, 1500, 2000]) { pg.seek(t); pg.renderSide(); } });
        tryIt("the cutscene's settings", () => { pg.sel = null; pg.renderSide(); });
        const m = F.compileManifest(A.project);
        ok(m.cutscenes && m.cutscenes[cut.id] && m.cutscenes[cut.id].tracks.length === cut.tracks.length, "the cutscene compiles into the manifest");
        tryIt("open the schedules view", () => A.open({ kind: "schedules" }));
        const sp = A.page;
        const add = [...document.querySelectorAll("#work .cut-top select")].pop();
        add.value = "?"; window.prompt = () => "cook"; add.dispatchEvent(new Event("change")); window.prompt = () => "smoke.lua";
        const sc = A.project.schedules.find((s) => s.who === "cook");
        ok(!!sc, "a person is scheduled");
        A.open({ kind: "schedules" });
        const grid = A.page.canvas;
        A.page.draw();
        const x9 = A.page.xOf(9 * 60 + 10);
        grid.dispatchEvent(new MouseEvent("dblclick", pt(grid, x9, 26 + 17)));
        ok(sc.slots.length === 1 && sc.slots[0].from === "09:00", "a double-click makes a slot (" + (sc.slots[0] && sc.slots[0].from) + ")");
        A.page.draw();
        press(grid, [A.page.xOf(9 * 60 + 30), 26 + 17], [A.page.xOf(11 * 60 + 30), 26 + 17]);
        ok(sc.slots[0].from === "11:00" && sc.slots[0].to === "12:00", "a slot dragged two hours later (" + sc.slots[0].from + " to " + sc.slots[0].to + ")");
        A.page.minute = 11 * 60 + 15; A.page.draw();
        ok(/cook/.test(document.querySelector("#work .sched-where").textContent), "where everyone is, answered");
        sc.slots.push(Object.assign(NeoSchedules.newSlot(), { from: "11:30", to: "13:00", scene: sc.slots[0].scene, days: sc.slots[0].days }));
        ok(NeoSchedules.clashes(A.project).length === 1, "a clash is found");
        tryIt("the waiting rules", () => { A.page.sel = null; A.page.renderSide(); });
        ok(F.compileManifest(A.project).schedules.cook.slots.length === 2, "the schedule compiles into the manifest");
        A.project.schedules.splice(A.project.schedules.indexOf(sc), 1);
        A.project.cutscenes.splice(A.project.cutscenes.indexOf(cut), 1);
        void sp;
    }

    // Script and languages: the page opens, a language added, a line translated in it, the filters, the interface's
    // words, recordings turned on and each spoken line's recording state shown.
    {
        tryIt("open the script and languages page", () => A.open({ kind: "lines" }));
        ok(document.querySelectorAll("#work .lines-table tr").length > 10, "the lines are listed with their ids");
        window.prompt = () => "de";
        const addLang = [...document.querySelectorAll("#work button")].find((b) => b.textContent === "+ language");
        if (addLang) addLang.click();
        window.prompt = () => "smoke.lua";
        ok(A.project.languages.list.some((x) => x.id === "de") && !!A.files["languages/de.json"], "a language is added with its table");
        const area = document.querySelector("#work .lines-target textarea");
        if (area) { area.value = "Übersetzt."; area.dispatchEvent(new Event("change")); }
        const tde = NeoLines.table(A.files, "de");
        ok(Object.values(tde.lines).some((e) => e.text === "Übersetzt."), "a line is translated in the page");
        ok(!!document.querySelector("#work .ln-chip.ln-done"), "the line translated shows as translated");
        NeoScriptPage.view.show = "missing";
        tryIt("show the lines not translated", () => A.open({ kind: "lines" }));
        NeoScriptPage.view.show = "texts";
        tryIt("show the interface's words", () => A.open({ kind: "lines" }));
        ok(document.querySelectorAll("#work .lines-table tr").length > 50, "the interface's words are listed");
        NeoScriptPage.view.show = "all";
        A.project.languages.recordings.on = true;
        tryIt("open the page with recordings on", () => A.open({ kind: "lines" }));
        ok(!!document.querySelector("#work .lines-rec .ln-missing"), "a spoken line without a recording shows as missing");
        ok(F.compileManifest(A.project).languages.list.length === 2 && F.compileLua(A.project).includes("neo.lines({"), "the languages and the lines compile");
        ok(A.check().some((x) => /Deutsch: \d+ of \d+ lines have no translation/.test(x.text)), "the checks list the lines not translated");
        A.project.languages.recordings.on = false;
        A.project.languages.list = A.project.languages.list.filter((x) => x.id !== "de");
    }

    // Panoramas and 3D models: a scene made a panorama (a sketch room), a box and a polygon drawn by direction on the
    // view and on the strip, a place moved about the sphere, a facing's tab turning to it, Preview; a model read from
    // OBJ, its page opened for an item, a region added and set by a click on the model.
    if (window.PanoramaEditor) {
        const pano = Object.assign(F.newScene("pano"), { description: "A round room." });
        pano.facings = [Object.assign(F.newFacing("n"), { yaw: 0 }), Object.assign(F.newFacing("s"), { yaw: 180 })];
        A.project.scenes.push(F.normalize({ scenes: [pano] }).scenes[0]);
        const ps = A.project.scenes[A.project.scenes.length - 1];
        tryIt("open a flat scene's settings and make it a panorama", () => {
            ps.panorama = null;
            A.open({ kind: "scene", id: "pano" });
            const make = [...document.querySelectorAll("#work button")].find((b) => b.textContent === "Make it a panorama");
            make.click();
        });
        ok(!!ps.panorama && A.page instanceof PanoramaEditor, "the scene is a panorama, edited in the panorama editor");
        const pe = A.page;
        await new Promise((r) => requestAnimationFrame(r));
        tryIt("draw the panorama's view", () => pe.draw());
        const pc = pe.canvas;
        const pr = pc.getBoundingClientRect();
        const pev = (type, x, y) => pc.dispatchEvent(new PointerEvent(type, { clientX: pr.left + x * pe.zoom * (pr.width / pc.width), clientY: pr.top + y * pe.zoom * (pr.height / pc.height), pointerId: 4, bubbles: true }));
        pe.view = "";
        pe.tool = "rect";
        tryIt("drag a box of directions", () => { pev("pointerdown", 540, 260); pev("pointermove", 740, 460); pev("pointerup", 740, 460); });
        const boxPlace = ps.places[ps.places.length - 1];
        ok(boxPlace && Array.isArray(boxPlace.at) && Math.abs(boxPlace.at[0]) < 2 && boxPlace.at[2] > 5, "the box became a place by direction (" + (boxPlace && boxPlace.at) + ")");
        pe.tool = "select";
        const yaw0 = boxPlace.at[0];
        tryIt("move the place about the sphere", () => { pev("pointerdown", 640, 360); pev("pointermove", 740, 360); pev("pointerup", 740, 360); });
        ok(boxPlace.at[0] > yaw0 + 2, "the place turned with the drag (" + boxPlace.at.join(",") + ")");
        tryIt("turn the view by dragging the empty sphere", () => { pev("pointerdown", 100, 600); pev("pointermove", 300, 600); pev("pointerup", 300, 600); });
        ok(Math.abs(pe.look.yaw) > 5, "the view turned (" + Math.round(pe.look.yaw) + ")");
        tryIt("the strip view", () => { pe.layout = "strip"; pe.renderTop(); pe.fit(); });
        pe.tool = "poly";
        const sr = pc.getBoundingClientRect();
        const sev = (type, x, y) => pc.dispatchEvent(new PointerEvent(type, { clientX: sr.left + x * pe.zoom * (sr.width / pc.width), clientY: sr.top + y * pe.zoom * (sr.height / pc.height), pointerId: 4, bubbles: true }));
        tryIt("click a polygon of directions on the strip", () => { sev("pointerdown", 600, 300); sev("pointerdown", 700, 300); sev("pointerdown", 700, 360); sev("pointerdown", 600, 300); });
        const polyPlace = ps.places[ps.places.length - 1];
        ok(polyPlace && Array.isArray(polyPlace.dirs) && polyPlace.dirs.length === 6, "the polygon became a place of three directions");
        tryIt("a facing's tab turns the view to it", () => { pe.layout = "view"; pe.view = "s"; pe.turnTo(ps.facings[1]); pe.renderTop(); pe.draw(); });
        ok(Math.abs(Math.abs(pe.look.yaw) - 180) < 1, "the view looks south");
        tryIt("preview turning, and stop", () => { pe.togglePreview(); pe.togglePreview(); });
        ok(F.compileLua(A.project).includes("panorama = {") && F.compileLua(A.project).includes("dirs = {"), "the panorama compiles");
        // (A cube model, its page for an item, a region set by a click.)
        const cubeObj = ["o body", "v -1 -1 1", "v 1 -1 1", "v 1 1 1", "v -1 1 1", "v -1 -1 -1", "v 1 -1 -1", "v 1 1 -1", "v -1 1 -1",
            "f 1 2 3 4", "f 6 5 8 7", "f 2 6 7 3", "f 5 1 4 8", "f 4 3 7 8", "o base", "f 5 6 2 1"].join("\n");
        A.setFile("models/cube.obj", new TextEncoder().encode(cubeObj));
        const key = A.project.items.find((x) => x.id === "key");
        key.inspect = NeoSpace.newModel("models/cube.obj");
        tryIt("open the item's model page", () => A.open({ kind: "model", id: "item:key" }));
        const mc = document.querySelector("#work canvas.model-view");
        ok(!!mc, "the model is drawn on its page");
        const add = [...document.querySelectorAll("#work button")].find((b) => b.textContent === "+ region");
        tryIt("add a region", () => add.click());
        const mr = mc ? mc.getBoundingClientRect() : null;
        if (mc) tryIt("click the model to set the region", () => {
            const at = { clientX: mr.left + mr.width / 2, clientY: mr.top + mr.height / 2, pointerId: 5, bubbles: true };
            mc.dispatchEvent(new PointerEvent("pointerdown", at)); mc.dispatchEvent(new PointerEvent("pointerup", at));
        });
        const rg = key.inspect.regions[0];
        ok(rg && rg.part === "body" && Array.isArray(rg.at) && Array.isArray(rg.face) && rg.face[2] > 0.9, "the region took the front of the body (" + (rg && JSON.stringify([rg.part, rg.at, rg.face])) + ")");
        ok(F.compileLua(A.project).includes("inspect = {") && F.compileLua(A.project).includes("regions = {"), "the item's model compiles");
        tryIt("open the model file's page", () => A.open({ kind: "model", id: "models/cube.obj" }));
        key.inspect = null;
        A.project.scenes = A.project.scenes.filter((s) => s.id !== "pano");
    }

    // A voice's custom timbre and Play (js/voice.js): the fields shown, started from the preset, changed, compiled;
    // Play heard through the link (a stand-in answering with a short WAVE file).
    {
        const ada = A.project.characters.find((c) => c.id === "ada");
        ada.voice.timbre = "reed";
        tryIt("open the character's voice", () => A.open({ kind: "character", id: "ada" }));
        const customBox = document.querySelector("#work .voice-fields input[type=checkbox][id^='voice-custom']");
        ok(!!customBox && document.querySelector("#work .voice-custom").hidden, "the voice offers a custom timbre, hidden until chosen");
        tryIt("choose a custom timbre", () => { customBox.checked = true; customBox.dispatchEvent(new Event("change")); });
        ok(ada.voice.custom && JSON.stringify(ada.voice.custom.harmonics) === JSON.stringify(NeoVoice.PRESETS.reed.harmonics) && ada.voice.custom.vowel_ms === 66,
            "the custom timbre starts from its preset (" + JSON.stringify(ada.voice.custom) + ")");
        const settings = [...document.querySelectorAll("#work .voice-setting input")];
        ok(settings.length === NeoVoice.FIELDS.length && document.querySelectorAll("#work .voice-harmonic input").length >= 8, "every setting and the harmonic mix has a field (" + settings.length + ")");
        const breath = settings.find((x) => x.getAttribute("aria-label") === "Breath");
        tryIt("change the breath", () => { breath.value = "0.25"; breath.dispatchEvent(new Event("input")); });
        ok(ada.voice.custom.breath === 0.25 && /custom = \{ harmonics = \{ 1, 0, 0\.3333333333333333/.test(F.compileLua(A.project)) && /breath = 0\.25/.test(F.compileLua(A.project)),
            "the custom timbre reaches the script");
        const wav = "UklGRiwAAABXQVZFZm10IBAAAAABAAEAIlYAAESsAAACABAAZGF0YQgAAAAAAAAAAAAAAA==";
        let asked = null;
        const keep = window.NeoAuthorLink;
        window.NeoAuthorLink = { connected: () => true, ask: async (cmd) => { asked = cmd; return { ok: true, wav, ms: 0, volume: 90 }; } };
        const playBtn = [...document.querySelectorAll("#work .voice-fields button")].find((b) => b.textContent === "Play");
        playBtn.click();
        for (let i = 0; i < 40 && !/Heard from|could not/.test(document.querySelector("#work .voice-fields [role=status]").textContent); i++) await new Promise((r) => setTimeout(r, 50));
        const said = document.querySelector("#work .voice-fields [role=status]").textContent;
        ok(asked && asked.cmd === "voice" && asked.who === "ada" && asked.voice.custom && asked.voice.custom.breath === 0.25 && /the game playing/.test(said),
            "Play asks the engine through the link, the custom timbre with it (" + said + ")");
        window.NeoAuthorLink = keep;
        delete ada.voice.custom;
    }
    // A rename that reaches the Lua: the preview by file and line, confirmed.
    {
        A.setFile("scripts/game.lua", "-- smoke: hall\nneo.on('x', function() if neo.scene_now() == \"hall\" then neo.go(\"hall\") end end)\nlocal hall = \"hall way\"\n");
        const hallScene = A.project.scenes.find((s) => s.id === "hall");
        const idBox = A.idField("scene", hallScene);
        idBox.value = "lobby";
        idBox.dispatchEvent(new Event("change"));
        await new Promise((r) => setTimeout(r, 20));
        const preview = document.querySelector("dialog.rename-preview");
        ok(!!preview && preview.querySelectorAll(".rename-line").length === 1 && /line 2/.test(preview.textContent) && /scripts\/game\.lua/.test(preview.textContent),
            "renaming shows the Lua lines it changes, by file and line");
        const yes = preview && [...preview.querySelectorAll("button")].find((b) => b.textContent === "Rename everywhere");
        if (yes) yes.click();
        await new Promise((r) => setTimeout(r, 20));
        ok(hallScene.id === "lobby" && F.text(A.files["scripts/game.lua"]) === "-- smoke: hall\nneo.on('x', function() if neo.scene_now() == \"lobby\" then neo.go(\"lobby\") end end)\nlocal hall = \"hall way\"\n",
            "confirmed, the scene and its exact names in the Lua are renamed, the comment and other strings left");
    }

    ok(errors.length === 0, "no page errors" + (errors.length ? ": " + errors.join(" | ") : ""));
    out.push(failed ? "SMOKE FAIL (" + failed + ")" : "SMOKE PASS");
    document.getElementById("smoke").textContent = out.join("\n");
    // (smoke.html#scene=ID, #conversation=ID ...: that page left open, for a screenshot.)
    const shown = /^#(\w+)(?:=(.+))?$/.exec(location.hash);
    if (shown) { document.getElementById("smoke").hidden = true; A.open({ kind: shown[1], id: shown[2] && decodeURIComponent(shown[2]) }); }
})().catch((e) => { document.getElementById("smoke").textContent = "SMOKE FAIL: " + e.stack; });
