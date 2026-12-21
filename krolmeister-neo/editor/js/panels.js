// Part of the Krolmeister Project (2019-2026).
// The editor's other pages: the game's settings, items, characters (with their voices), puzzles, flags and
// variables, journal and tasks, hints, handlers, scripts, assets, and the package page.
(function (root) {
    "use strict";
    const F = root.NeoFormat;
    const { h, text, choice, check, form, condition, steps, table } = root.NeoForms;
    const A = () => root.NeoApp;
    const page = (title, ...kids) => ({ el: h("div", null, h("h2", { text: title }), ...kids) });

    const P = {};
    // The level and Easier last chosen for each puzzle's Try, by puzzle id.
    const trials = new Map();

    P.game = function () {
        const g = A().project.game;
        const num2 = (arr, labels) => h("div.row", null, ...[0, 1].map((i) => {
            const b = h("input", { type: "number", value: arr[i], title: labels[i], style: "width:90px;flex:0 0 90px" });
            b.addEventListener("input", () => { arr[i] = Number(b.value) || 0; A().changed(); });
            return b;
        }));
        const pv = g.player.voice;
        return page("The game",
            form([
                ["Title", text(g, "title", { onChange: () => A().showName() })],
                ["Id", text(g, "id", { placeholder: "lower-case-with-dashes", title: "The package's name and the saves' folder" })],
                ["Version", text(g, "version", { placeholder: "1.0.0" })],
                ["Year", text(g, "year")],
                ["Maker", text(g, "maker")],
                ["Icon", text(g, "icon", { list: "dl-pictures", placeholder: "a PNG for the launcher" })],
                ["Start scene", text(g.start, "scene", { list: "dl-scenes" })],
                ["Start facing", text(g.start, "facing", { placeholder: "optional" })],
                ["Screen", num2(g.screen, ["width", "height"])],
                ["Scene part", num2(g.scene, ["width", "height"])],
                ["Seed", text(g, "seed", { number: true, title: "The game's chance: the same seed plays the same everywhere" })],
                ["Take sound", text(g, "take_sound", { list: "dl-sounds", placeholder: "played when an item is given" })],
                ...[].concat(...F.extensions.filter((x) => x.gameRows).map((x) => x.gameRows(g, root.NeoForms))),
            ]),
            h("h3", { text: "The player" }),
            form([
                ["Name", text(g.player, "name")],
                ["Caption color", text(g.player, "color", { list: "dl-colors" })],
                ["Voice", voiceRow(pv, "player", () => "")],
            ]),
            h("h3", { text: "Features" }),
            form([
                [null, check(g.clock, "on", "Game clock (shown on the bar)")],
                ["Clock starts", h("div.row", null, "day", text(g.clock, "start_day", { number: true, width: "70px" }), "at", text(g.clock, "start", { width: "80px", placeholder: "09:00" }),
                    "minutes per second", text(g.clock, "minutes_per_second", { number: true, width: "70px", title: "0: the clock moves only when told" }),
                    choice(g.clock, "hours", [["12", "12-hour"], ["24", "24-hour"]]))],
                [null, check(g, "hints", "Hint button whenever there are hints")],
                ["Hint voice", text(g, "hint_voice", { list: "dl-speakers", placeholder: "narrator" })],
                ["Hint cost", h("div.row", null, text(g, "hint_cost_ms", { number: true, width: "100px" }), h("span.hint", { text: "ms off a countdown" }))],
                [null, check(g, "babble", "Babble voices")],
                [null, check(g, "captions_wait_for_click", "Captions stay until clicked")],
                [null, check(g, "checkpoint_at_start", "Checkpoint at the start of a new game")],
                [null, check(g, "graybox", "Graybox: draw every click place over pictures too (while working)")],
                ["Difficulty levels", text(g, "levels", { area: true, rows: 3, placeholder: "one a line, easiest first: id | Name | what it changes" })],
                ["Default level", h("div.row", null, text(g, "level_default", { width: "160px", placeholder: "the first" }),
                    "in the menu", choice(g, "level_menu", [["show", "shown"], ["change", "shown, changeable"], ["lower", "shown, lowered only"], ["hidden", "not shown"]]))],
                ["Accessibility", h("div", null, check(g.access, "no_timers", "No timers (no countdowns, no timed puzzles)"),
                    check(g.access, "countdown_number", "Countdown shown as a number"), check(g.access, "easier_puzzles", "Easier puzzles"),
                    check(g.access, "caption_hold", "Captions wait for a click"), check(g.access, "caption_speed", "Caption speed"))],
                ["Own options", text(g, "access_own", { area: true, rows: 2, placeholder: "one a line: id | Name | on (on by default)" })],
                ["Extra manifest", text(g, "extra", { area: true, mono: true, rows: 4, placeholder: "{ \"texts\": { \"menu\": \"Menu\" } }: more manifest keys, as JSON" })],
            ]),
            h("h3", { text: "Sprite sheets" }),
            h("p.hint", { text: "A sprite sheet is a picture of frames of one size, read left to right and top to bottom. Its name can be given wherever a picture is, with the frame (from 1) beside it; the frame picker shows them." }),
            table(g.sprites, [{ key: "name", label: "Name", width: "140px" }, { key: "picture", label: "Picture", opts: { list: "dl-pictures" } },
                { key: "frame_w", label: "Frame width", opts: { number: true }, width: "90px" }, { key: "frame_h", label: "Frame height", opts: { number: true }, width: "90px" },
                { key: "frames", label: "Frames", opts: { number: true }, width: "70px" }, { key: "ms", label: "ms a frame", opts: { number: true }, width: "80px" },
                { key: "loop", label: "Loops", kind: "check", width: "60px" }], () => root.NeoKit.newSprite(F.freshId(g.sprites.map((x) => x.name), "sprite")), { addLabel: "+ sprite sheet", onChange: () => A().fillLists() }),
            h("h3", { text: "When a new game starts" }), steps(g.on_start));
    };

    // A voice's fields, with its custom timbre and Play (js/voice.js).
    function voiceRow(v, who, filter) { return root.NeoVoice.fields(v, { who, filter }); }

    P.item = function (id) {
        const it = A().find("item", id);
        if (!it) return page("Item not found");
        const combos = h("div");
        const render = () => {
            combos.textContent = "";
            it.combine.forEach((c, i) => combos.append(h("div.card.nested", null, h("div.card-head", null, h("span", { text: "With" }), text(c, "with", { list: "dl-items" }), h("span.grow"),
                h("button.small.danger", { text: "✕", onclick: () => { it.combine.splice(i, 1); A().changed(); render(); } })), steps(c.steps, { label: "what combining does" }))));
            combos.append(h("button.small", { text: "+ combine with an item", onclick: () => { it.combine.push({ with: "", steps: [] }); A().changed(); render(); } }));
        };
        render();
        const pic = it.picture ? A().previewImg(it.picture) : null;
        return page("Item " + it.id,
            h("div.row", null, h("button.small.danger", { text: "Remove item", onclick: () => A().removeThing("item", it.id) })),
            form([
                ["Id", A().idField("item", it)],
                ["Name", text(it, "name")],
                ["Picture", text(it, "picture", { list: "dl-pictures", placeholder: "empty: an icon of its kind" })],
                [null, pic],
                ["Icon kind", choice(it, "icon", F.ICONS, { empty: "a round token" })],
                ["Color", text(it, "color", { list: "dl-colors" })],
                ["Look", text(it, "look", { area: true, rows: 2, placeholder: "said when it is looked at" })],
                ["Reads", text(it, "read", { list: "dl-documents", placeholder: "a document a click on it in the bar opens (optional)" })],
                ...[].concat(...F.extensions.filter((x) => x.itemRows).map((x) => x.itemRows(it, root.NeoForms))),
            ]),
            h("h3", { text: "Combining (the item in hand used on this one)" }), combos);
    };

    P.character = function (id) {
        const c = A().find("character", id);
        if (!c) return page("Character not found");
        return page("Character " + c.id,
            h("div.row", null, h("button.small.danger", { text: "Remove character", onclick: () => A().removeThing("character", c.id) })),
            form([
                ["Id", A().idField("character", c)],
                ["Name", text(c, "name")],
                ["Caption color", text(c, "color", { list: "dl-colors" })],
                ["Filter", choice(c, "filter", F.FILTERS, { empty: "none" })],
                ["Sketch shape", text(c, "shape", { list: "dl-shapes" })],
                ["Picture", text(c, "picture", { list: "dl-pictures" })],
                ["Voice", voiceRow(c.voice, c.id, () => c.filter || "")],
            ]),
            h("p.hint", { text: "Play makes the line with the engine's own babble, as the game will say it: through the game playing in the authoring player, else the player page unseen. Only where no player page answers is a rough preview made in the browser, and it says so." }));
    };

    P.puzzle = function (id) {
        const z = A().find("puzzle", id);
        if (!z) return page("Puzzle not found");
        const body = h("div");
        const pieceTable = (list, label) => {
            for (let i = 0; i < list.length; i++) if (typeof list[i] === "string") list[i] = { id: list[i], label: list[i] };
            return h("div", null, h("div.hint", { text: label }), table(list, [
                { key: "id", label: "Id", width: "120px" }, { key: "label", label: "Label" }, { key: "color", label: "Color", opts: { list: "dl-colors" }, width: "110px" },
                { key: "picture", label: "Picture", opts: { list: "dl-pictures" } }], () => ({ id: "p" + (list.length + 1), label: "", color: "", picture: "" }), { onChange: () => redrawLayout() }));
        };
        const idList = (obj, key, label) => {
            const box = h("input", { type: "text", value: obj[key].join(", "), placeholder: "ids, separated by commas" });
            box.addEventListener("input", () => { obj[key] = box.value.split(",").map((s) => s.trim()).filter(Boolean); A().changed(); });
            return [label, box];
        };
        const kindPart = () => {
            body.textContent = "";
            if (z.kind === "code" && z.input === "keys") {
                body.append(form([["Answer", text(z, "answer", { onChange: redrawLayout })]]), pieceTable(z.keys, "Keys (empty: one for each symbol below)"),
                    form([["Symbols", text(z, "symbols", { placeholder: "0123456789", onChange: redrawLayout })]]));
            } else if (z.kind === "code") body.append(form([["Answer", text(z, "answer", { onChange: redrawLayout })], ["Symbols", text(z, "symbols", { placeholder: "0123456789" })], ["Dials", text(z, "length", { number: true, width: "80px", title: "0: as many as the answer", onChange: redrawLayout })]]));
            if (z.kind === "order") body.append(pieceTable(z.pieces, "Pieces"), form([idList(z, "order_answer", "Answer (in order)"), [null, check(z, "shuffle", "Shuffled at the start")]]));
            if (z.kind === "match") {
                body.append(pieceTable(z.left, "Left"), pieceTable(z.right, "Right"), h("div.hint", { text: "Pairs" }),
                    table(z.pairs, [{ key: "left", label: "Left id" }, { key: "right", label: "Right id" }], () => ({ left: "", right: "" })));
            }
            if (z.kind === "sequence") body.append(pieceTable(z.buttons, "Buttons"), form([idList(z, "sequence", "Steps (button ids)"),
                ["Shown for", text(z, "show_ms", { number: true, width: "90px" })], ["Time to press", text(z, "time_ms", { number: true, width: "90px", title: "ms; 0: no limit" })],
                ["Too late text", text(z, "late_text")]]));
            if (z.kind === "custom") {
                const draw = new root.CodeEditor({ value: z.draw_lua, height: 220, words: A().words, onChange: (v) => { z.draw_lua = v; A().changed(); } });
                const tick = new root.CodeEditor({ value: z.tick_lua, height: 140, words: A().words, onChange: (v) => { z.tick_lua = v; A().changed(); } });
                body.append(h("div.hint", { text: "draw(p, draw): draws the puzzle each frame; p.solve(), p.leave(), p.wrong(text), p.state (its own table)" }), draw.el,
                    h("div.hint", { text: "tick(p, ms): moves it on (optional)" }), tick.el);
            }
            const own = root.NeoKit.optionsShown(z);
            if (own.length) body.append(h("h3", { text: "Options of a " + z.kind + " puzzle" }), form(own.map(optionRow)));
            if (z.kind === "make") {
                const g = A().project.game;
                body.append(h("h3", { text: "The base" }), root.NeoKitBase.panel(z, { size: [Number(g.scene[0]) || 1280, Number(g.scene[1]) || 720], onChange: redrawLayout }));
            } else if (!F.PUZZLE_KINDS.includes(z.kind)) {
                const g = A().project.game;
                body.append(h("h3", { text: "Options of a " + z.kind + " puzzle" }), root.NeoKitPanel.panel(z, { levels: F.levelsOf(g),
                    size: [Number(g.scene[0]) || 1280, Number(g.scene[1]) || 720], onChange: redrawLayout }));
                if (F.isPresetKind(z.kind)) body.append(h("div.row", null, root.NeoKitBase.detachButton(z, { levels: F.levelsOf(g), game: g, onDone: () => A().open({ kind: "puzzle", id: z.id }) }),
                    h("span.hint", { text: "One way: the puzzle becomes a make puzzle, its structures, takes, effects and goals edited directly." })));
            }
        };
        // A kit option as a field: [key, label, type, default, choices].
        const optionRow = ([key, label, type, d, choices]) => {
            if (type === "yesno") return [null, check(z, key, label, { onChange: () => { if (key === "clear" || key === "enter" || key === "mask") redrawLayout(); } })];
            if (type === "choice") return [label, choice(z, key, choices, d === "" ? { empty: "the kit's", onChange: () => kindAndTune() } : { onChange: () => kindAndTune() })];
            return [label, text(z, key, { number: true, width: "100px", placeholder: String(d) })];
        };
        // The layout view, drawn again when what lays out the parts changes.
        let layout = null;
        const layoutBox = h("div");
        const layoutPart = () => { layoutBox.textContent = ""; layout = new root.PuzzleLayout(z); layoutBox.append(layout.el); };
        const redrawLayout = () => { if (layout) { layout.draw(); clearTimeout(layoutTimer); layoutTimer = setTimeout(() => layout.renderSide(), 600); } };
        let layoutTimer = null;
        // Settings by difficulty level and for "easier puzzles": one row a setting, one column a level, then Easier.
        // A blank cell keeps the puzzle's own setting.
        const tune = h("div");
        const tunePart = () => {
            tune.textContent = "";
            const g = A().project.game;
            const levels = F.levelsOf(g);
            const cols = levels.map((l) => ({ head: l.name, get: () => z.levels[l.id] || {}, put: (o) => { z.levels[l.id] = o; } }));
            cols.push({ head: "Easier", get: () => z.easier, put: (o) => { z.easier = o; } });
            const t = h("table.list-table");
            t.append(h("tr", null, h("th", { text: "Setting" }), ...cols.map((c) => h("th", { text: c.head }))));
            const all = F.tuneSettingsOf(z);
            const rows = all.filter((r) => !r[3]);
            const shownKeys = new Set(all.map((r) => r[0]));
            for (const c of cols) for (const k of Object.keys(c.get())) if (!shownKeys.has(k)) { shownKeys.add(k); rows.push([k, k + " (not a setting of this kind: clear it)", "stray"]); }
            for (const [key, label, type] of rows) {
                const tr = h("tr" + (type === "stray" ? ".stray" : ""), null, h("td", { text: label, title: key }));
                for (const c of cols) {
                    const v = c.get()[key];
                    const zeroNone = F.TUNE_ZERO_IS_NONE.has(key);
                    const box = h("input", { type: "text", value: v === true ? "yes" : v === false ? (zeroNone ? "0" : "no") : v == null ? "" : String(v),
                        placeholder: type === "yesno" ? "yes / no" : type === "number" ? (zeroNone ? "number (0: none)" : key === "length" ? "1 or more" : "number") : "" });
                    box.addEventListener("input", () => {
                        const o = Object.assign({}, c.get());
                        const val = F.tuneValue(box.value, type === "stray" ? "any" : type);
                        const bad = val === null || (key === "length" && val === 0);
                        box.classList.toggle("bad", bad);
                        box.title = bad ? (val === null ? (type === "yesno" ? "yes or no" : "a number") : "1 or more; blank uses every step") + ": not kept" : "";
                        if (val === undefined || bad) delete o[key]; else o[key] = val;
                        c.put(o);
                        A().changed();
                    });
                    tr.append(h("td", null, box));
                }
                t.append(tr);
            }
            const own = h("input", { type: "text", value: z.tune_own.join(", "), placeholder: "more settings by name, separated by commas" });
            own.addEventListener("change", () => { z.tune_own = own.value.split(",").map((s) => s.trim()).filter(Boolean); A().changed(); tunePart(); });
            tune.append(
                h("p.hint", { text: levels.length ? "A blank cell keeps the puzzle's own setting. Easier applies on top of the level while the player's Easier puzzles option is on."
                    : "The game declares no difficulty levels (the game's page), so only Easier is shown. Easier applies while the player's Easier puzzles option is on." }),
                t, form([["Own settings", own]]),
                h("p.hint", { text: z.kind === "custom" ? "A custom puzzle reads the result in p.def, with p.level and p.easier." : "Own settings are passed to the puzzle as given; the kit's stock ones are listed above." }));
        };
        const kindAndTune = () => { kindPart(); tunePart(); tryPart(); behaviorPart(); layoutPart(); };
        // What every kind takes: press behavior, the parts on solve and on wrong, the reset, and sounds.
        const behavior = h("div");
        const behaviorPart = () => {
            behavior.textContent = "";
            const K = root.NeoKit;
            behavior.append(form(K.BEHAVIOR.map(optionRow).concat(K.SOUND_EVENTS.map((ev) => ["Sound: " + ev, text(z.sounds, ev, { list: "dl-sounds", placeholder: "played on " + ev })]))),
                h("p.hint", { text: "These hold for every part; a part picked in the layout above may have its own press, delay and sounds. A blank choice keeps the kit's way for this kind." }));
        };
        // Try: this puzzle alone in the player, at a level and with Easier on or off (kept for this visit only).
        const tryRow = h("div");
        const tryPart = () => {
            tryRow.textContent = "";
            const g = A().project.game;
            const levels = F.levelsOf(g);
            const was = trials.get(z.id) || {};
            const t = { level: F.trialLevel(A().project, was.level), easier: !!was.easier && !!g.access.easier_puzzles, graybox: !!was.graybox, sketch_only: !!was.sketch_only };
            const keep = () => trials.set(z.id, { level: t.level, easier: t.easier, graybox: t.graybox, sketch_only: t.sketch_only });
            const level = levels.length ? h("select", { title: "The difficulty level to try it at" }, ...levels.map((l) => h("option", { value: l.id, text: l.name, selected: l.id === t.level }))) : null;
            if (level) { level.value = t.level; level.addEventListener("change", () => { t.level = level.value; keep(); }); }
            const easier = g.access.easier_puzzles ? h("label", null, h("input", { type: "checkbox", checked: t.easier, onchange: (e) => { t.easier = e.target.checked; keep(); } }), " Easier") : null;
            tryRow.append(h("div.row.try-row", null,
                h("button.primary", { text: "Try it", title: "Play this puzzle alone in Krolmeister's browser client", onclick: () => A().tryPuzzle({ puzzle: z.id, level: t.level, easier: t.easier, graybox: t.graybox, sketch_only: t.sketch_only }) }),
                level ? h("span.hint", { text: "Level" }) : null, level, easier,
                h("label", { title: "Outline every part and spot with its id" }, h("input", { type: "checkbox", className: "try-graybox", checked: t.graybox, onchange: (e) => { t.graybox = e.target.checked; keep(); } }), " Graybox"),
                h("label", { title: "Draw the puzzle as if no picture existed" }, h("input", { type: "checkbox", className: "try-sketch", checked: t.sketch_only, onchange: (e) => { t.sketch_only = e.target.checked; keep(); } }), " Sketch only")),
                h("p.hint", { text: "Try it plays this puzzle alone, with the game's pictures, sounds and settings. Solved or left, the player says so and opens it again fresh; a wrong try is said and the puzzle stays open. The steps below (when solved, left or wrong) do not run in a trial, nor the game's start steps, since they could move the story." }));
        };
        kindPart();
        tunePart();
        tryPart();
        behaviorPart();
        layoutPart();
        const hints = h("textarea", { rows: 2, value: z.hints.join("\n"), placeholder: "one hint a line: the Hint button gives them in turn while the puzzle is open" });
        hints.addEventListener("input", () => { z.hints = hints.value.split("\n").map((x) => x.trim()).filter(Boolean); A().changed(); });
        return page("Puzzle " + z.id,
            h("div.row", null, h("button.small.danger", { text: "Remove puzzle", onclick: () => A().removeThing("puzzle", z.id) })),
            tryRow,
            form([
                ["Id", A().idField("puzzle", z)],
                ["Kind", h("div.row", null, choice(z, "kind", F.puzzleKinds(), { onChange: kindAndTune }),
                    h("button.small.browse-types", { text: "Puzzle types…", title: "What each kind does, its options and parts; choose one for this puzzle", onclick: () => root.NeoKitBrowser.openFrom(z.id, z.kind) }))],
                ["Title", text(z, "title", { onChange: redrawLayout })],
                ["Prompt", text(z, "prompt", { area: true, rows: 2, onChange: redrawLayout })],
                ["Backdrop", text(z, "picture", { list: "dl-pictures", placeholder: "a picture, or a color below", onChange: redrawLayout })],
                ["Color", text(z, "color", { list: "dl-colors", onChange: redrawLayout })],
                [null, check(z, "leave", "A Leave button", { onChange: redrawLayout })],
                ["Wrong text", text(z, "wrong_text")],
                ["Solved text", text(z, "solved_text")],
            ]),
            h("h3", { text: "Settings" }), body,
            h("h3", { text: "Hints" }), hints,
            h("h3", { text: "Layout" }), layoutBox,
            h("h3", { text: "Behavior" }), behavior,
            h("h3", { text: "By difficulty, and easier" }), tune,
            h("p.hint", { text: "Solving sets the flag solved." + z.id + "." }),
            h("h3", { text: "When solved" }), steps(z.on_solve),
            h("h3", { text: "When left" }), steps(z.on_leave),
            h("h3", { text: "When a try is wrong" }), steps(z.on_wrong));
    };

    P.flags = function () {
        const p = A().project;
        return page("Flags and variables",
            h("p.hint", { text: "Flags are on or off; variables hold a number or words. Both are kept in saves. Listing them here lets the checks catch misspelled names." }),
            h("h3", { text: "Flags" }), table(p.flags, [{ key: "name", label: "Name", width: "220px" }, { key: "initial", label: "On at start", kind: "check", width: "90px" }, { key: "note", label: "Note" }], () => ({ name: "", initial: false, note: "" }), { addLabel: "+ flag" }),
            h("h3", { text: "Variables" }), table(p.vars, [{ key: "name", label: "Name", width: "220px" }, { key: "initial", label: "At start", width: "120px" }, { key: "note", label: "Note" }], () => ({ name: "", initial: 0, note: "" }), { addLabel: "+ variable" }),
            h("h3", { text: "Rename" }), renameRow(),
            h("h3", { text: "Where each is used" }), usage());
    };
    // Renaming a flag or variable: in every step and condition, its list, and (once the lines are confirmed) the Lua.
    function renameRow() {
        const p = A().project;
        const names = (kind) => {
            const set = new Set((kind === "flag" ? p.flags : p.vars).map((x) => x.name).filter(Boolean));
            F.walk(p, (st) => { for (const s of st) if (s.kind === kind && s.name) set.add(s.name); }, (c) => { for (const t of c.terms) if (t.kind === kind && t.name) set.add(t.name); });
            return [...set].sort();
        };
        const pick = { kind: "flag", from: "", to: "" };
        const fromList = h("select", { "aria-label": "The name now" });
        const fill = () => { fromList.textContent = ""; for (const n of names(pick.kind)) fromList.append(h("option", { value: n, text: n })); pick.from = fromList.value; };
        const kindChoice = h("select", { "aria-label": "Flag or variable" }, h("option", { value: "flag", text: "flag" }), h("option", { value: "var", text: "variable" }));
        kindChoice.addEventListener("change", () => { pick.kind = kindChoice.value; fill(); });
        fromList.addEventListener("change", () => { pick.from = fromList.value; });
        const toBox = h("input", { type: "text", placeholder: "its new name", "aria-label": "The new name" });
        fill();
        return h("div.row", null, kindChoice, fromList, "to", toBox, h("button.small", { text: "Rename…", onclick: async () => {
            const from = fromList.value, to = toBox.value.trim();
            if (!from || !to || from === to) return;
            if (names(pick.kind).includes(to) && !confirm("The " + (pick.kind === "var" ? "variable" : "flag") + " " + to + " is used already: the two become one. Go on?")) return;
            const done = await root.NeoRename.run(pick.kind, from, to, () => root.NeoRename.renameData(p, A().files, pick.kind, from, to));
            if (done) A().open({ kind: "flags" });
        } }));
    }
    function usage() {
        const p = A().project;
        const uses = new Map();
        const add = (name, how, where) => { if (!name) return; if (!uses.has(name)) uses.set(name, []); uses.get(name).push(how + " in " + F.whereText(where)); };
        F.walk(p, (st, w) => { for (const s of st) if (s.kind === "flag" || s.kind === "var") add(s.name, "set", w); },
            (c, w) => { for (const t of c.terms) if (t.kind === "flag" || t.kind === "var") add(t.name, "read", w); });
        const ul = h("ul");
        for (const [name, list] of [...uses].sort()) ul.append(h("li", null, h("strong", { text: name }), ": " + list.join("; ")));
        return uses.size ? ul : h("p.hint", { text: "No step or condition uses a flag or variable yet." });
    }

    P.journal = function () {
        const p = A().project;
        return page("Journal and tasks",
            h("p.hint", { text: "Entries are written by a \"Journal entry\" step; tasks are added and marked done by steps." }),
            h("h3", { text: "Journal entries" }), table(p.journal, [{ key: "id", label: "Id", width: "180px" }, { key: "text", label: "Text", kind: "area" }], () => ({ id: F.freshId(p.journal.map((j) => j.id), "entry"), text: "" }), { addLabel: "+ entry" }),
            h("h3", { text: "Tasks" }), table(p.tasks, [{ key: "id", label: "Id", width: "180px" }, { key: "text", label: "Text", kind: "area" }], () => ({ id: F.freshId(p.tasks.map((t) => t.id), "task"), text: "" }), { addLabel: "+ task" }));
    };

    P.hints = function () {
        const p = A().project;
        const list = h("div");
        const render = () => {
            list.textContent = "";
            p.hints.forEach((hn, i) => list.append(h("div.card", null, h("div.card-head", null, h("strong.grow", { text: "Hint " + (i + 1) }),
                h("button.small", { text: "↑", disabled: i === 0, onclick: () => { [p.hints[i - 1], p.hints[i]] = [p.hints[i], p.hints[i - 1]]; A().changed(); render(); } }),
                h("button.small.danger", { text: "✕", onclick: () => { p.hints.splice(i, 1); A().changed(); render(); } })),
                condition(hn.when, "Given when"), text(hn, "text", { area: true, rows: 2, placeholder: "the hint" }))));
            list.append(h("button.small", { text: "+ hint", onclick: () => { p.hints.push({ text: "", when: F.newCondition() }); A().changed(); render(); } }));
        };
        render();
        return page("Hints", h("p.hint", { text: "The first hint whose condition holds is given. The Hint button shows while a countdown runs, or always with the game's Hints setting." }), list);
    };

    P.handlers = function () {
        const p = A().project;
        const list = h("div");
        const render = () => {
            list.textContent = "";
            p.handlers.forEach((hd, i) => list.append(h("div.card", null, h("div.card-head", null, h("span", { text: "Name" }), text(hd, "name"), h("span.grow"),
                h("button.small.danger", { text: "✕", onclick: () => { p.handlers.splice(i, 1); A().changed(); render(); } })), steps(hd.steps))));
            list.append(h("button.small", { text: "+ handler", onclick: () => { p.handlers.push({ name: F.freshId(p.handlers.map((x) => x.name), "handler"), steps: [] }); A().changed(); render(); } }));
        };
        render();
        return page("Handlers", h("p.hint", { text: "Named steps that a timer (the \"Start timer\" step), a clock alarm or a countdown calls by name. A script may also define handlers with neo.on." }), list);
    };

    P.script = function (path) {
        const files = A().files;
        if (files[path] == null) return page("Script not found");
        const editor = new root.CodeEditor({ value: F.text(files[path]), fill: true, words: A().words, onChange: (v) => { A().setFile(path, v); } });
        const inList = A().project.scripts.includes(path);
        const el = h("div", { style: "display:flex;flex-direction:column;flex:1;min-height:0" },
            h("div.scene-top", null, h("strong", { text: path }),
                inList ? h("span.hint", { text: "run at start, in the scripts' order" }) : h("button.small", { text: "Run it at start", onclick: () => { A().project.scripts.push(path); A().changed(); A().open({ kind: "script", id: path }); } }),
                inList ? h("button.small", { text: "Don't run it", onclick: () => { const s = A().project.scripts; s.splice(s.indexOf(path), 1); A().changed(); A().open({ kind: "script", id: path }); } }) : null),
            editor.el);
        return { el, fill: true, editor, focus: () => editor.focus() };
    };

    P.generated = function () {
        const editor = new root.CodeEditor({ value: F.compileLua(A().project), fill: true });
        editor.ta.readOnly = true;
        return { el: h("div", { style: "display:flex;flex-direction:column;flex:1;min-height:0" }, h("div.scene-top", null, h("strong", { text: F.MAIN_SCRIPT }),
            h("span.hint", { text: "What the editor writes for the engine (read only). Your own Lua goes in scripts/." })), editor.el), fill: true };
    };

    P.assets = function () {
        const files = A().files;
        const used = A().usedAssets();
        const grid = h("div.assets");
        const paths = Object.keys(files).filter((f) => !F.isGenerated(f) && !/\.lua$/i.test(f) && f !== F.PROJECT_FILE).sort();
        for (const f of paths) {
            const isPic = F.PICTURE_EXT.test(f), isSound = F.SOUND_EXT.test(f);
            const box = h("div.asset");
            if (isPic) box.append(A().previewImg(f));
            if (isSound) {
                const au = h("audio", { controls: true, style: "width:100%" });
                au.src = A().url(f);
                box.append(au);
            }
            box.append(h("div", { text: f }), h("div.hint", { text: (files[f].length / 1024).toFixed(1) + " KB" }),
                h("button.small", { text: "Rename…", title: "A new path for the file, changed wherever the project and its Lua name it", onclick: () => renameFile(f) }));
            if (!used.has(f) && (isPic || isSound)) box.append(h("div.unused", { text: "not used" }));
            grid.append(box);
        }
        return page("Assets",
            h("div.row", null, h("button", { text: "Import files…", onclick: () => A().importAssets() }),
                h("span.hint", { text: "PNG pictures; Ogg Vorbis or WAVE sounds; TrueType or OpenType fonts; Lua scripts. Game packages and other files are refused." })),
            h("p.hint", { text: paths.length + " files" }), grid);
    };

    async function renameFile(from) {
        const app = A();
        const to = (prompt("The new path of " + from + ":", from) || "").trim().replace(/\\/g, "/").replace(/^\/+/, "");
        if (!to || to === from) return;
        if (app.files[to] != null) { app.toast("There is already a file " + to + "."); return; }
        if (from.split(".").pop().toLowerCase() !== to.split(".").pop().toLowerCase()) { app.toast("A file keeps its kind: " + to + " does not end as " + from + " does."); return; }
        const done = await root.NeoRename.run("file", from, to, () => {
            root.NeoRename.renameData(app.project, app.files, "file", from, to);
            app.changedFiles.add(to);
        });
        if (done) {
            app.fillLists();
            app.toast("Renamed to " + to + "." + (app.folder ? " The folder keeps the old file too: the editor never deletes files." : ""), 6000);
            app.open({ kind: "assets" });
        }
    }

    P.package = function () {
        const p = A().project;
        const problems = A().check();
        const errors = problems.filter((x) => x.level === "error").length;
        const members = F.packageMembers(p, A().files);
        const size = members.reduce((s, [, d]) => s + d.length, 0);
        return page("Package",
            h("p", { text: errors ? errors + " error(s) to fix before the package will play well; see the list below the page." : "No errors found." }),
            h("div.row", null,
                h("button.primary", { text: "Write " + F.packageName(p), onclick: () => A().writePackage() }),
                h("button", { text: "Play", onclick: () => A().play() }),
                h("button", { text: "See the generated script", onclick: () => A().open({ kind: "generated" }) })),
            h("p.hint", { text: "The package is one uncompressed ZIP (" + members.length + " files, " + (size / 1024).toFixed(0) + " KB), for manual distribution: every Krolmeister client with NEO opens it." }),
            h("h3", { text: "Play in the editor" }),
            form([
                ["Player page", (() => {
                    const box = h("input", { type: "text", value: root.NeoPlay.playerUrl(), placeholder: "the address of Krolmeister's browser client" });
                    box.addEventListener("change", () => root.NeoPlay.setPlayerUrl(box.value.trim()));
                    return box;
                })()],
            ]),
            h("p.hint", { text: "Play writes the package and hands it to the player page in a new window. Where the player page cannot take it, the package is downloaded to open by hand." }),
            h("h3", { text: "In the package" }),
            h("ul", null, ...members.map(([n, d]) => h("li", { text: n + " (" + d.length + " bytes)" }))));
    };

    root.NeoPanels = P;
})(typeof self !== "undefined" ? self : globalThis);
