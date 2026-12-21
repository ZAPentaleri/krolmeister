// Part of the Krolmeister Project (2019-2026).
// The project format and everything that depends on the NEO package format (docs/spec/neo-package-format.md,
// API 1), kept in this one module: the project's data model and its defaults, the names the editor offers (palette,
// shapes, icons, pointers, the Lua API), the compiler from a project to a package's files (manifest.json and the
// generated main script), and the checks.
//
// A project is a folder: neo-project.json (the editor's data), the maker's own scripts (scripts/*.lua) and assets
// (pictures, sounds, typefaces). Saving also writes manifest.json and game.lua beside them, so the folder itself is a
// NEO game folder that krolneo and neo_pack.py take as it is.
(function (root) {
    "use strict";
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const Kit = root.NeoKit || (typeof require !== "undefined" ? require("./kit.js") : null);
    const KitPanel = root.NeoKitPanel || (typeof require !== "undefined" ? require("./kitpanel.js") : null);
    const KitBase = () => root.NeoKitBase || (typeof require !== "undefined" ? require("./kitbase.js") : null);

    const F = {};
    F.PROJECT_FILE = "neo-project.json";
    F.PROJECT_FORMAT = "krolmeister-neo-editor";
    F.PROJECT_VERSION = 1;
    F.MAIN_SCRIPT = "game.lua";
    F.API = 1;

    F.PALETTE = {
        slate: [74, 85, 104], sand: [196, 176, 140], sage: [132, 150, 120], rose: [186, 120, 128],
        night: [34, 40, 62], cream: [236, 226, 200], brick: [150, 72, 56], sea: [64, 118, 140],
        plum: [110, 72, 110], moss: [88, 110, 64], wood: [128, 88, 56], stone: [140, 140, 132],
        gold: [214, 172, 64], silver: [186, 190, 196], ink: [28, 30, 38], paper: [244, 238, 220],
        sky: [150, 196, 226], red: [196, 64, 56], green: [72, 156, 88], blue: [64, 104, 196],
        yellow: [230, 200, 80], white: [255, 255, 255], black: [0, 0, 0], gray: [128, 128, 128],
        teal: [56, 140, 132], orange: [222, 132, 56], brass: [181, 148, 80], steel: [112, 124, 138],
    };
    F.SHAPES = ["door", "exit", "window", "desk", "table", "counter", "person", "shelf", "bookcase", "cabinet", "chair",
        "box", "chest", "crate", "luggage", "mailbag", "safe", "machine", "panel", "keypad", "picture", "painting", "lamp",
        "plant", "phone", "computer", "bed", "sign", "note", "stairs", "clock", "item", "water"];
    F.SHAPE_COLORS = {
        door: "wood", window: "sky", desk: "wood", table: "wood", counter: "wood", person: "rose", item: "gold",
        shelf: "wood", bookcase: "wood", chair: "wood", box: "sand", chest: "wood", safe: "steel", picture: "brass",
        painting: "brass", lamp: "yellow", plant: "moss", phone: "ink", computer: "steel", bed: "plum", sign: "paper",
        note: "paper", stairs: "stone", exit: "cream", panel: "steel", keypad: "steel", clock: "brass", cabinet: "wood",
        machine: "steel", water: "sea", luggage: "brick", mailbag: "sand", crate: "sand",
    };
    F.ICONS = ["key", "note", "letter", "paper", "ticket", "book", "coin", "ring", "card", "photo", "phone", "bottle", "tool", "box"];
    F.POINTERS = ["arrow", "look", "zoom", "go", "back", "turn-left", "turn-right", "talk", "take", "use"];
    F.TIMBRES = ["soft", "reed", "buzz", "bright", "breathy", "hollow"];
    F.FILTERS = ["intercom", "phone", "radio", "muffled"];
    F.PUZZLE_KINDS = ["code", "order", "match", "sequence", "custom"];
    // The kinds a puzzle may be: the stock kinds above (their own pages), then the kit's presets (the options panel
    // built from the kit's schema, js/kitpanel.js).
    F.puzzleKinds = () => F.PUZZLE_KINDS.concat(KitPanel.presetNames().filter((k) => !F.PUZZLE_KINDS.includes(k) && k !== "make"), ["make"]);
    F.isPresetKind = (kind) => !F.PUZZLE_KINDS.includes(kind) && KitPanel.isPreset(kind);
    F.PICTURE_EXT = /\.png$/i;
    F.SOUND_EXT = /\.(ogg|wav)$/i;
    F.FONT_EXT = /\.(ttf|otf)$/i;

    // Step kinds (what a click, a reply, a puzzle's end or a scene's entry does), with their fields, in order of use.
    F.STEPS = {
        say: { label: "Say a line", fields: ["who", "text", "filter"] },
        go: { label: "Go to scene", fields: ["scene", "facing"] },
        zoom: { label: "Open close-up", fields: ["scene"] },
        back: { label: "Leave close-up", fields: [] },
        give: { label: "Give item", fields: ["item"] },
        take: { label: "Take item away", fields: ["item"] },
        talk: { label: "Start conversation", fields: ["conversation"] },
        puzzle: { label: "Open puzzle", fields: ["puzzle"] },
        flag: { label: "Set flag", fields: ["name", "value"] },
        var: { label: "Set variable", fields: ["name", "op", "value"] },
        journal: { label: "Journal entry", fields: ["entry"] },
        task_add: { label: "Add task", fields: ["task"] },
        task_done: { label: "Task done", fields: ["task"] },
        sound: { label: "Play sound", fields: ["sound"] },
        music: { label: "Music", fields: ["sound"] },
        timer: { label: "Start timer", fields: ["handler", "ms"] },
        clock: { label: "Advance clock", fields: ["minutes"] },
        checkpoint: { label: "Checkpoint", fields: [] },
        win: { label: "Win", fields: ["text"] },
        lose: { label: "Lose", fields: ["text"] },
        lua: { label: "Run Lua", fields: ["code"] },
        layer: { label: "Change layer", fields: ["layer", "visible", "opacity", "ms", "offset"] },
        if: { label: "If", fields: ["when", "then"] },
    };
    // Condition terms (all must hold, or any one with "any").
    F.TERMS = {
        flag: { label: "Flag", fields: ["name", "is"] },
        var: { label: "Variable", fields: ["name", "op", "value"] },
        item: { label: "Item carried", fields: ["item", "is"] },
        visited: { label: "Scene visited", fields: ["scene", "is"] },
        task: { label: "Task done", fields: ["task", "is"] },
        journal: { label: "Journal has", fields: ["entry", "is"] },
        clock: { label: "Clock between", fields: ["from", "to"] },
        lua: { label: "Lua expression", fields: ["code"] },
    };
    F.OPS = ["==", "~=", "<", "<=", ">", ">="];

    // Features in modules of their own (js/knowledge.js and others) join in here. Each may add step kinds to F.STEPS
    // and condition terms to F.TERMS, and give any of: normalize(out, raw), walk(p, fn, cfn), stepLines(p, s) and
    // termLua(t) (Lua for its own kinds, else null), compileLua(p, out, trial), compileManifest(p, m, trial),
    // validate(p, files, add), reach(p, follow, visit), leftOut(path) and words(p) (names offered as you type);
    // placePairs(place, pairs) (a click place's own fields, as [key, Lua] pairs), placeRows(place, forms, redraw) (their
    // rows in the scene editor's place form), adopt(manifest, p) (a hand-written game's manifest read in) and
    // lineIds(p) (the ids of the lines a caption may name) and placeDoes(place) (a click place does something by a field
    // of the feature's own); and the pairs a scene, facing, item or layer adds to its Lua table: scenePairs(p, s, pairs),
    // facingPairs(p, s, f, pairs), itemPairs(p, it) -> pairs, layerPairs(l, pairs).
    F.extensions = [];
    F.extend = (x) => { F.extensions.push(x); return x; };

    // The NEO API names (API 1), for completion in the Lua editor.
    F.LUA_API = [
        ["neo.scene", "(id, def)", "Defines a scene"], ["neo.item", "(id, def)", "Defines an item"],
        ["neo.character", "(id, def)", "Defines a character"], ["neo.conversation", "(id, def)", "Defines a conversation"],
        ["neo.on", "(name, fn)", "A named handler (timers, alarms, the countdown)"], ["neo.on_start", "(fn)", "Runs as a new game starts"],
        ["neo.include", "(path)", "Runs another script"], ["neo.hints", "(list)", "Hints: {{when = fn, text = ...}}"],
        ["neo.go", "(scene[, facing])", "Goes to a scene"], ["neo.push", "(scene[, facing])", "Opens a close-up"],
        ["neo.pop", "()", "Returns from a close-up"], ["neo.turn", "(1 | -1 | facing)", "Turns"],
        ["neo.scene_now", "()", "The scene and facing now"], ["neo.visited", "(scene)", "Times a scene was entered"],
        ["neo.flag", ".name", "Flags"], ["neo.var", ".name", "Variables"], ["neo.random", "(m, n)", "A seeded whole number"],
        ["neo.give", "(item)", "Gives an item"], ["neo.take", "(item)", "Takes an item away"], ["neo.has", "(item)", "Whether an item is carried"],
        ["neo.hand", "([item | false])", "The item in hand"], ["neo.items", "()", "The items carried"],
        ["neo.say", "(who, text[, {filter}])", "A caption"], ["neo.talk", "(id[, node])", "Begins a conversation"],
        ["neo.talking", "()", "The conversation going on"], ["neo.busy", "()", "A caption, conversation or puzzle going on"],
        ["neo.journal.add", "([id,] text)", "A journal entry"], ["neo.journal.has", "(id)", ""],
        ["neo.tasks.add", "(id, text)", "A task"], ["neo.tasks.done", "(id)", ""], ["neo.tasks.is_done", "(id)", ""], ["neo.tasks.has", "(id)", ""],
        ["neo.timer.start", "(name, ms[, every])", "A timer calling neo.on(name)"], ["neo.timer.stop", "(name)", ""], ["neo.timer.left", "(name)", ""],
        ["neo.clock.now", "()", "Day and minute"], ["neo.clock.day", "()", ""], ["neo.clock.time", "()", "\"HH:MM\""],
        ["neo.clock.text", "()", ""], ["neo.clock.period", "()", ""], ["neo.clock.set", "(day, \"HH:MM\")", ""],
        ["neo.clock.advance", "(minutes)", ""], ["neo.clock.between", "(\"09:00\", \"17:00\"[, day])", ""], ["neo.clock.at", "(handler, \"HH:MM\"[, day])", "An alarm"],
        ["neo.countdown.start", "{ms = ..., on_end = \"handler\"}", "A visible countdown"], ["neo.countdown.stop", "()", ""],
        ["neo.countdown.left", "()", ""], ["neo.countdown.add", "(ms)", ""],
        ["neo.hint", "()", "Gives the hint now"], ["neo.hints_used", "()", ""], ["neo.checkpoint", "([name])", ""],
        ["neo.lose", "(text)", "The game lost"], ["neo.win", "(text)", "The game won"],
        ["neo.save", "(slot)", ""], ["neo.load", "(slot)", ""],
        ["neo.sound", "(name[, opts])", "Plays a sound"], ["neo.music", "(name | nil[, opts])", "The music"],
        ["neo.stop_sound", "(channel)", ""], ["neo.playing", "(channel)", ""],
        ["neo.puzzle.code", "{...}", "Dials and Try"], ["neo.puzzle.order", "{...}", "Pieces put in order"],
        ["neo.puzzle.match", "{...}", "Pairs joined"], ["neo.puzzle.sequence", "{...}", "Buttons pressed in order"],
        ["neo.puzzle.custom", "{...}", "A puzzle in Lua"], ["neo.puzzle.close", "()", ""], ["neo.puzzle.open_now", "()", ""],
        ["neo.draw.fill", "(x, y, w, h, color)", ""], ["neo.draw.frame", "(x, y, w, h, color[, t])", ""],
        ["neo.draw.line", "(x1, y1, x2, y2, color[, t])", ""], ["neo.draw.circle", "(x, y, r, color[, filled])", ""],
        ["neo.draw.text", "(s, x, y, w, h, size, color, align, bold)", ""], ["neo.draw.picture", "(name, x, y, w, h)", ""],
        ["neo.draw.shape", "(kind, x, y, w, h, color, label)", ""], ["neo.draw.icon", "(kind, x, y, size, color)", ""],
        ["neo.draw.button", "(key, x, y, w, h, label, act)", ""], ["neo.draw.spot", "(key, x, y, w, h, act[, pointer])", ""],
    ].map(([name, args, doc]) => ({ name, args, doc }));

    // ── the data model ─────────────────────────────────────────────────────────
    F.newCondition = () => ({ any: false, terms: [] });

    F.newPlace = (id, rect) => ({
        id, label: "", rect: rect || [40, 40, 120, 120], poly: null, kind: "panel", color: "", draw: false, picture: "",
        pointer: "", sound: "", when: F.newCondition(), look: "", click: [], uses: [], layer: "", frame: "", warp: null,
    });
    F.newFacing = (id) => ({ id, picture: "", description: "", color: "", places: [], layers: [] });
    F.newScene = (id) => ({
        id, title: "", picture: "", description: "", color: "slate", places: [], facings: [], start_facing: "",
        back: "", turn: true, music: "", on_enter: [], on_leave: [], note: "", map: null, layers: [],
    });
    F.newItem = (id) => ({ id, name: "", picture: "", icon: "", color: "", look: "", combine: [] });
    F.newCharacter = (id) => ({
        id, name: "", color: "", filter: "", shape: "person", picture: "",
        voice: { on: true, pitch: 200, speed: 1, timbre: "soft", variation: 0.3, volume: 90 },
    });
    F.newNode = (id) => ({ id, say: [], steps: [], go: "", replies: [] });
    F.newReply = () => ({ text: "", once: false, quiet: false, when: F.newCondition(), say: [], steps: [], go: "", done: false });
    F.newConversation = (id) => ({ id, with: "", start: "hello", picture: "", on_end: [], nodes: [F.newNode("hello")] });
    F.newPuzzle = (id, kind) => Object.assign({
        id, kind: kind || "code", title: "", prompt: "", picture: "", color: "", leave: true, wrong_text: "", solved_text: "",
        answer: "", symbols: "0123456789", length: 0,
        pieces: [], order_answer: [], shuffle: true,
        left: [], right: [], pairs: [],
        buttons: [], sequence: [], show_ms: 600, time_ms: 0, late_text: "",
        draw_lua: "", tick_lua: "",
        levels: {}, easier: {}, tune_own: [], kit: {},
        on_solve: [], on_leave: [], on_wrong: [],
        keys: [], layout: {}, decor: [], spots: [], layers: [], sounds: {}, hints: [],
    }, F.optionDefaults());
    // Every kit option at its default (Kit.BEHAVIOR and Kit.OPTIONS).
    F.optionDefaults = function () {
        const out = {};
        for (const [k, , , d] of Kit.allOptions()) if (!(k in out)) out[k] = d;
        return out;
    };
    // A decor (drawn, never clicked) and a spot (an extra click place with its own steps) of a puzzle.
    F.newDecor = (id) => ({ id, picture: "", frame: "", shape: "panel", color: "", label: "", x: 40, y: 40, w: 120, h: 80, warp: null, layer: "", over: false, when: F.newCondition() });
    F.newSpot = (id) => ({ id, x: 40, y: 40, w: 100, h: 100, pointer: "use", layer: "", when: F.newCondition(), steps: [] });

    // The stock settings a puzzle may change by difficulty level and for the player's "easier puzzles" option:
    // [setting, label, "yesno" or "number"], by kind; every kind has the first two.
    F.TUNE_COMMON = [["hint_at_once", "First hint at once", "yesno"], ["skip_after", "Skip after wrong tries", "number"]];
    F.TUNE_BY_KIND = {
        code: [["given", "Dials given", "number"], ["tolerance", "Dial tolerance", "number"]],
        order: [["given", "Places given", "number"], ["shuffle", "Shuffled", "yesno"]],
        match: [["given", "Pairs given", "number"]],
        sequence: [["length", "Steps used", "number"], ["tolerance", "Wrong presses allowed", "number"], ["show_ms", "Shown for (ms)", "number"], ["time_ms", "Time to press (ms)", "number"]],
        custom: [],
    };
    F.tuneSettingsOf = function (z) {
        const stock = F.TUNE_COMMON.concat(F.TUNE_BY_KIND[z.kind] || [], F.isPresetKind(z.kind) ? KitPanel.levelRows(z.kind) : []);
        const names = new Set(stock.map((s) => s[0]));
        return stock.concat((z.tune_own || []).filter((n) => n && !names.has(n)).map((n) => [n, n, "any"]));
    };
    // Settings where 0 means "none": written as false, which the kit reads as no limit and no Skip button.
    F.TUNE_ZERO_IS_NONE = new Set(["time_ms", "skip_after"]);
    // A cell read by its row's type ("number", "yesno" or "any"): blank is none (undefined); a cell that does not
    // read as its type is null. A number row takes a number; a yes/no row takes yes/no (or 1/0); an "any" row takes
    // yes/no as true/false, a number written plainly (no leading zeros) as a number, and anything else as words.
    const CANONICAL = /^-?(0|[1-9]\d*)(\.\d+)?$/;
    F.tuneValue = function (s, type) {
        const t = String(s == null ? "" : s).trim();
        if (t === "") return undefined;
        if (type === "number") return CANONICAL.test(t) || /^-?\d+(\.\d+)?$/.test(t) ? Number(t) : null;
        if (type === "yesno") return /^(yes|true|on|1)$/i.test(t) ? true : /^(no|false|off|0)$/i.test(t) ? false : null;
        if (/^(yes|true|on)$/i.test(t)) return true;
        if (/^(no|false|off)$/i.test(t)) return false;
        if (CANONICAL.test(t)) return Number(t);
        return t;
    };
    // A setting's value as Lua, by its JavaScript type.
    F.tuneLua = function (k, v) {
        if (v !== null && typeof v === "object") return F.luaValue(v);
        if (typeof v === "boolean") return v ? "true" : "false";
        if (typeof v === "number") return v === 0 && F.TUNE_ZERO_IS_NONE.has(k) ? "false" : String(v);
        return L(v);
    };

    F.newProject = function (title) {
        const id = String(title || "new game").toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") || "new-game";
        return F.normalize({
            format: F.PROJECT_FORMAT, version: F.PROJECT_VERSION,
            game: { id, title: title || "New game", version: "0.1.0", start: { scene: "start", facing: "" } },
            scenes: [Object.assign(F.newScene("start"), {
                title: "First scene", description: "Describe the scene here. It is drawn as a sketch until it has a picture.",
            })],
            scripts: ["scripts/game.lua"],
        });
    };

    function arr(v) { return Array.isArray(v) ? v : []; }
    function cond(v) { return v && Array.isArray(v.terms) ? { any: !!v.any, terms: v.terms } : F.newCondition(); }
    function fill(base, v) { return Object.assign(base, v || {}); }

    // Every field present, whatever an older or hand-edited project left out.
    F.normalize = function (p) {
        p = p || {};
        const g = fill({
            id: "new-game", title: "New game", version: "0.1.0", year: "", maker: "", icon: "",
            screen: [1280, 800], scene: [1280, 720], start: { scene: "", facing: "" }, seed: 1,
            player: { name: "You", color: "sky", voice: { on: true, pitch: 240, speed: 1.1, timbre: "soft", variation: 0.3, volume: 90 } },
            clock: { on: false, start_day: 1, start: "09:00", minutes_per_second: 0, hours: 12 },
            take_sound: "", hints: false, hint_voice: "", hint_cost_ms: 0, babble: true, captions_wait_for_click: false,
            graybox: false, checkpoint_at_start: true, extra: "", on_start: [],
            levels: "", level_default: "", level_menu: "show", access: {}, access_own: "", sprites: [],
        }, p.game);
        g.sprites = arr(g.sprites).map((x) => fill(Kit.newSprite(x.name || ""), x));
        g.access = fill({ no_timers: false, countdown_number: false, easier_puzzles: false, caption_hold: false, caption_speed: false }, g.access);
        g.on_start = arr(g.on_start);
        g.start = fill({ scene: "", facing: "" }, g.start);
        const out = {
            format: F.PROJECT_FORMAT, version: F.PROJECT_VERSION, game: g,
            scenes: arr(p.scenes).map((s) => {
                const sc = fill(F.newScene(s.id), s);
                sc.places = arr(sc.places).map(normPlace);
                sc.layers = normLayers(sc.layers);
                sc.facings = arr(sc.facings).map((f) => { const fc = fill(F.newFacing(f.id), f); fc.places = arr(fc.places).map(normPlace); fc.layers = normLayers(fc.layers); return fc; });
                sc.on_enter = arr(sc.on_enter); sc.on_leave = arr(sc.on_leave);
                return sc;
            }),
            items: arr(p.items).map((i) => { const it = fill(F.newItem(i.id), i); it.combine = arr(it.combine); return it; }),
            characters: arr(p.characters).map((c) => { const ch = fill(F.newCharacter(c.id), c); ch.voice = fill(F.newCharacter("").voice, c.voice); return ch; }),
            conversations: arr(p.conversations).map((c) => {
                const cv = fill(F.newConversation(c.id), c);
                cv.on_end = arr(cv.on_end);
                cv.nodes = arr(c.nodes).map((n) => {
                    const nd = fill(F.newNode(n.id), n);
                    nd.say = arr(nd.say); nd.steps = arr(nd.steps);
                    nd.replies = arr(nd.replies).map((r) => { const rp = fill(F.newReply(), r); rp.when = cond(rp.when); rp.say = arr(rp.say); rp.steps = arr(rp.steps); return rp; });
                    return nd;
                });
                return cv;
            }),
            puzzles: arr(p.puzzles).map((z) => {
                const pz = fill(F.newPuzzle(z.id, z.kind), z);
                for (const k of ["pieces", "order_answer", "left", "right", "pairs", "buttons", "sequence", "tune_own", "on_solve", "on_leave", "on_wrong", "keys", "hints"]) pz[k] = arr(pz[k]);
                for (const k of ["levels", "easier", "layout", "sounds", "kit"]) if (!pz[k] || typeof pz[k] !== "object" || Array.isArray(pz[k])) pz[k] = {};
                pz.decor = arr(pz.decor).map((d) => { const x = fill(F.newDecor(d.id || ""), d); x.when = cond(x.when); return x; });
                pz.spots = arr(pz.spots).map((d) => { const x = fill(F.newSpot(d.id || ""), d); x.steps = arr(x.steps); x.when = cond(x.when); return x; });
                pz.layers = normLayers(pz.layers);
                return pz;
            }),
            flags: arr(p.flags).map((f) => fill({ name: "", initial: false, note: "" }, f)),
            vars: arr(p.vars).map((v) => fill({ name: "", initial: 0, note: "" }, v)),
            journal: arr(p.journal).map((j) => fill({ id: "", text: "" }, j)),
            tasks: arr(p.tasks).map((t) => fill({ id: "", text: "" }, t)),
            hints: arr(p.hints).map((h) => { const hn = fill({ text: "", when: null }, h); hn.when = cond(hn.when); return hn; }),
            handlers: arr(p.handlers).map((h) => { const hd = fill({ name: "", steps: [] }, h); hd.steps = arr(hd.steps); return hd; }),
            scripts: arr(p.scripts).filter((s) => typeof s === "string"),
        };
        for (const x of F.extensions) if (x.normalize) x.normalize(out, p);
        return out;
    };
    function normLayers(list) {
        return arr(list).map((l) => {
            const x = fill(Kit.newLayer(l.id || ""), l);
            x.when = cond(x.when);
            x.offset = Array.isArray(x.offset) ? [Number(x.offset[0]) || 0, Number(x.offset[1]) || 0] : [0, 0];
            x.layers = normLayers(x.layers);
            return x;
        });
    }
    // Every layer of a stack, groups' layers too, depth first: [layer, ...].
    F.allLayers = function (list) {
        const out = [];
        const go = (xs) => { for (const l of xs || []) { out.push(l); if (l.group) go(l.layers); } };
        go(list);
        return out;
    };
    function normPlace(pl) {
        const p = fill(F.newPlace(pl.id), pl);
        p.when = cond(p.when);
        p.click = arr(p.click);
        p.uses = arr(p.uses).map((u) => fill({ item: "", steps: [] }, u));
        return p;
    }

    // ── walking a project ──────────────────────────────────────────────────────
    // Calls fn(steps, where) for every list of steps, and cfn(condition, where) for every condition.
    F.walk = function (p, fnTop, cfnTop) {
        const cfn = cfnTop || (() => {});
        // (The steps inside an If are walked as a list of their own, after its condition.)
        const fn = (steps, where) => {
            if (fnTop) fnTop(steps, where);
            for (const s of steps || []) {
                if (s.kind !== "if") continue;
                s.when = cond(s.when);
                s.then = arr(s.then);
                cfn(s.when, where);
                fn(s.then, where);
            }
        };
        fn(p.game.on_start, { kind: "game", id: p.game.id, part: "on start" });
        for (const s of p.scenes) {
            const w = { kind: "scene", id: s.id };
            fn(s.on_enter, Object.assign({ part: "on enter" }, w));
            fn(s.on_leave, Object.assign({ part: "on leave" }, w));
            for (const l of F.allLayers(s.layers)) cfn(l.when, Object.assign({ part: "layer " + l.id }, w));
            for (const f of s.facings) for (const l of F.allLayers(f.layers)) cfn(l.when, Object.assign({ facing: f.id, part: "layer " + l.id }, w));
            const views = [{ facing: "", places: s.places }].concat(s.facings.map((f) => ({ facing: f.id, places: f.places })));
            for (const v of views) {
                for (const pl of v.places) {
                    const pw = Object.assign({ facing: v.facing, place: pl.id }, w);
                    cfn(pl.when, Object.assign({ part: "live when" }, pw));
                    fn(pl.click, Object.assign({ part: "click" }, pw));
                    for (const u of pl.uses) fn(u.steps, Object.assign({ part: "use " + u.item }, pw));
                }
            }
        }
        for (const it of p.items) for (const c of it.combine) fn(c.steps, { kind: "item", id: it.id, part: "with " + c.with });
        for (const cv of p.conversations) {
            const w = { kind: "conversation", id: cv.id };
            fn(cv.on_end, Object.assign({ part: "on end" }, w));
            for (const n of cv.nodes) {
                fn(n.steps, Object.assign({ node: n.id, part: "node " + n.id }, w));
                n.replies.forEach((r, i) => {
                    cfn(r.when, Object.assign({ node: n.id, reply: i, part: "node " + n.id + ", reply " + (i + 1) }, w));
                    fn(r.steps, Object.assign({ node: n.id, reply: i, part: "node " + n.id + ", reply " + (i + 1) }, w));
                });
            }
        }
        for (const z of p.puzzles) {
            const w = { kind: "puzzle", id: z.id };
            fn(z.on_solve, Object.assign({ part: "on solve" }, w));
            fn(z.on_leave, Object.assign({ part: "on leave" }, w));
            fn(z.on_wrong, Object.assign({ part: "on wrong" }, w));
            for (const sp of z.spots) { cfn(sp.when, Object.assign({ part: "spot " + sp.id }, w)); fn(sp.steps, Object.assign({ part: "spot " + sp.id }, w)); }
            for (const d of z.decor) cfn(d.when, Object.assign({ part: "decor " + d.id }, w));
            for (const l of F.allLayers(z.layers)) cfn(l.when, Object.assign({ part: "layer " + l.id }, w));
        }
        p.hints.forEach((h, i) => cfn(h.when, { kind: "hints", id: String(i + 1), part: "hint " + (i + 1) }));
        for (const h of p.handlers) fn(h.steps, { kind: "handler", id: h.name, part: "handler " + h.name });
        for (const x of F.extensions) if (x.walk) x.walk(p, fn, cfn);
    };

    F.whereText = function (w) {
        if (!w) return "";
        let s = w.kind + " " + w.id;
        if (w.facing) s += " (" + w.facing + ")";
        if (w.place) s += ", place " + w.place;
        if (w.part) s += ": " + w.part;
        return s;
    };

    // ── compiling to Lua ───────────────────────────────────────────────────────
    function L(s) {
        s = s == null ? "" : String(s);
        let out = '"';
        for (const ch of s) {
            const c = ch.codePointAt(0);
            if (ch === "\\") out += "\\\\";
            else if (ch === '"') out += '\\"';
            else if (ch === "\n") out += "\\n";
            else if (ch === "\r") out += "\\r";
            else if (ch === "\t") out += "\\t";
            else if (c < 32 || c === 127) out += "\\" + String(c).padStart(3, "0");
            else out += ch;
        }
        return out + '"';
    }
    F.luaString = L;
    function num(v, d) { const n = Number(v); return Number.isFinite(n) ? String(n) : String(d); }
    function value(v) {
        if (v === true || v === "true") return "true";
        if (v === false || v === "false") return "false";
        if (v === "" || v == null) return "nil";
        if (typeof v === "number" || /^-?\d+(\.\d+)?$/.test(String(v).trim())) return String(Number(v));
        return L(v);
    }
    function colorLua(c) {
        if (!c) return null;
        return L(c);
    }

    function termLua(t) {
        const yes = t.is !== false && t.is !== "false";
        switch (t.kind) {
            case "flag": return (yes ? "" : "not ") + "neo.flag[" + L(t.name) + "]";
            case "var": {
                const op = F.OPS.includes(t.op) ? t.op : "==";
                const v = value(t.value);
                const numeric = /^-?\d/.test(v);
                return (numeric && op !== "==" && op !== "~=" ? "(neo.var[" + L(t.name) + "] or 0)" : "neo.var[" + L(t.name) + "]") + " " + op + " " + v;
            }
            case "item": return (yes ? "" : "not ") + "neo.has(" + L(t.item) + ")";
            case "visited": return "neo.visited(" + L(t.scene) + ")" + (yes ? " > 0" : " == 0");
            case "task": return (yes ? "" : "not ") + "neo.tasks.is_done(" + L(t.task) + ")";
            case "journal": return (yes ? "" : "not ") + "neo.journal.has(" + L(t.entry) + ")";
            case "clock": return "neo.clock.between(" + L(t.from || "00:00") + ", " + L(t.to || "23:59") + ")";
            case "lua": return "(" + (String(t.code || "").trim() || "true") + ")";
        }
        for (const x of F.extensions) { const r = x.termLua && x.termLua(t); if (r != null) return r; }
        return "true";
    }
    F.conditionExpr = function (c) {
        if (!c || !c.terms || c.terms.length === 0) return "true";
        return c.terms.map((t) => "(" + termLua(t) + ")").join(c.any ? " or " : " and ");
    };
    F.conditionLua = function (c) {
        if (!c || !c.terms || c.terms.length === 0) return null;
        return "function() return " + F.conditionExpr(c) + " end";
    };

    function entryText(p, list, id) {
        const e = p[list].find((x) => x.id === id);
        return e ? e.text : "";
    }

    // (F.markStep, when set, gives text put at the end of a step's first line: the authoring link's map from the
    // compiled lines to the steps, js/authoring.js. The lines are the same with it and without.)
    F.markStep = null;
    function stepLines(p, s) {
        const out = stepLinesOf(p, s);
        if (F.markStep && out.length) {
            const m = F.markStep(s);
            // (Every line of a step is marked, but for an If's own steps inside it, which are marked as theirs.)
            if (s.kind === "if") { out[0] += m; out[out.length - 1] += m; } else for (let i = 0; i < out.length; i++) out[i] += m;
        }
        return out;
    }
    function stepLinesOf(p, s) {
        switch (s.kind) {
            case "say": {
                // (The line's own id, js/lines.js, so that its recording and translation are its own.)
                const lid = s.lids && s.lids.text;
                const parts = [s.filter ? "filter = " + L(s.filter) : null, lid ? "id = " + L(lid) : null].filter(Boolean);
                const opts = parts.length ? ", { " + parts.join(", ") + " }" : "";
                return [s.who ? "neo.say(" + L(s.who) + ", " + L(s.text) + opts + ")" : (opts ? "neo.say(\"player\", " + L(s.text) + opts + ")" : "neo.say(" + L(s.text) + ")")];
            }
            case "go": return ["neo.go(" + L(s.scene) + (s.facing ? ", " + L(s.facing) : "") + ")"];
            case "zoom": return ["neo.push(" + L(s.scene) + ")"];
            case "back": return ["neo.pop()"];
            case "give": return ["neo.give(" + L(s.item) + ")"];
            case "take": return ["neo.take(" + L(s.item) + ")"];
            case "talk": return ["neo.talk(" + L(s.conversation) + ")"];
            case "puzzle": return ["PUZZLES[" + L(s.puzzle) + "]()"];
            case "flag": return ["neo.flag[" + L(s.name) + "] = " + (s.value === false || s.value === "false" ? "false" : "true")];
            case "var":
                if (s.op === "add") return ["neo.var[" + L(s.name) + "] = (neo.var[" + L(s.name) + "] or 0) + " + num(s.value, 1)];
                return ["neo.var[" + L(s.name) + "] = " + value(s.value)];
            case "journal": return ["neo.journal.add(" + L(s.entry) + ", " + L(entryText(p, "journal", s.entry)) + ")"];
            case "task_add": return ["neo.tasks.add(" + L(s.task) + ", " + L(entryText(p, "tasks", s.task)) + ")"];
            case "task_done": return ["neo.tasks.done(" + L(s.task) + ")"];
            case "sound": return ["neo.sound(" + L(s.sound) + ")"];
            case "music": return [s.sound ? "neo.music(" + L(s.sound) + ")" : "neo.music(nil)"];
            case "timer": return ["neo.timer.start(" + L(s.handler) + ", " + num(s.ms, 1000) + ")"];
            case "clock": return ["neo.clock.advance(" + num(s.minutes, 0) + ")"];
            case "checkpoint": return ["neo.checkpoint()"];
            case "win": return ["neo.win(" + L(s.text) + ")"];
            case "lose": return ["neo.lose(" + L(s.text) + ")"];
            case "lua": return String(s.code || "").split("\n");
            case "layer": {
                const h = "neo.layer(" + L(s.layer) + ")";
                const ms = Number(s.ms) > 0 ? ", " + num(s.ms, 0) : "";
                const out = [];
                if (s.visible === "show") out.push(h + ":show()");
                if (s.visible === "hide") out.push(h + ":hide()");
                if (s.opacity !== "" && s.opacity != null) out.push(h + ":fade(" + num(s.opacity, 1) + ms + ")");
                if (s.move && Array.isArray(s.offset)) out.push(h + ":move(" + num(s.offset[0], 0) + ", " + num(s.offset[1], 0) + ms + ")");
                return out.length ? out : ["-- (a Change layer step that changes nothing)"];
            }
            case "if": {
                const inner = [];
                for (const t of s.then || []) for (const l of stepLines(p, t)) inner.push("    " + l);
                return ["if " + F.conditionExpr(s.when) + " then"].concat(inner, ["end"]);
            }
        }
        for (const x of F.extensions) { const r = x.stepLines && x.stepLines(p, s); if (r != null) return r; }
        return ["-- (unknown step " + s.kind + ")"];
    }
    // A list of steps as a Lua function, or null when empty.
    F.stepsLua = function (p, steps, args, ind) {
        if (!steps || steps.length === 0) return null;
        ind = ind || "";
        const lines = [];
        for (const s of steps) for (const l of stepLines(p, s)) lines.push(ind + "    " + l);
        return "function(" + (args || "") + ")\n" + lines.join("\n") + "\n" + ind + "end";
    };

    // A Lua table from [key, luaText] pairs (null values left out).
    function table(pairs, ind, inline) {
        const kept = pairs.filter(([, v]) => v != null && v !== "");
        if (inline) return "{ " + kept.map(([k, v]) => (k == null ? v : key(k) + " = " + v)).join(", ") + " }";
        if (kept.length === 0) return "{}";
        return "{\n" + kept.map(([k, v]) => ind + "    " + (k == null ? v : key(k) + " = " + v)).join(",\n") + ",\n" + ind + "}";
    }
    function key(k) { return /^[A-Za-z_][A-Za-z0-9_]*$/.test(k) && !NeoLua.KEYWORDS.has(k) ? k : "[" + L(k) + "]"; }
    // Any value read from JSON as Lua: arrays as lists, objects as tables with their keys.
    F.luaValue = function (v) {
        if (v === null || v === undefined) return "nil";
        if (typeof v === "boolean") return v ? "true" : "false";
        if (typeof v === "number") return Number.isFinite(v) ? String(v) : "0";
        if (typeof v === "string") return L(v);
        if (Array.isArray(v)) return v.length ? "{ " + v.map(F.luaValue).join(", ") + " }" : "{}";
        const ks = Object.keys(v);
        return ks.length ? "{ " + ks.map((k) => key(k) + " = " + F.luaValue(v[k])).join(", ") + " }" : "{}";
    };
    function list(items, ind) {
        if (items.length === 0) return "{}";
        return "{\n" + items.map((t) => ind + "    " + t).join(",\n") + ",\n" + ind + "}";
    }

    const SIMPLE_POINTER = { go: "go", zoom: "zoom", talk: "talk", give: "take", puzzle: "use", say: "look", back: "back" };

    function frameLua(f) { return f === "" || f == null || !Number.isFinite(Number(f)) ? null : num(f, 1); }
    const numList = (xs) => "{ " + xs.map((v) => num(v, 0)).join(", ") + " }";
    // A warp as a Lua table, or null when it changes nothing.
    F.warpLua = function (w) {
        if (!Kit.hasWarp(w)) return null;
        const set = (v) => v !== undefined && v !== null && v !== "";
        const pairs = [["sx", set(w.sx) && Number(w.sx) !== 1 ? num(w.sx, 1) : null], ["sy", set(w.sy) && Number(w.sy) !== 1 ? num(w.sy, 1) : null],
            ["rotate", set(w.rotate) && Number(w.rotate) !== 0 ? num(w.rotate, 0) : null],
            ["skew", Array.isArray(w.skew) && (Number(w.skew[0]) || Number(w.skew[1])) ? numList(w.skew) : null],
            ["flip", w.flip ? L(w.flip) : null], ["alpha", set(w.alpha) && Number(w.alpha) !== 1 ? num(w.alpha, 1) : null],
            ["origin", Array.isArray(w.origin) && w.origin.length === 2 ? numList(w.origin) : null],
            ["quad", Kit.isQuad(w) ? numList(w.quad) : null],
            ["src", Array.isArray(w.src) && w.src.length === 4 ? numList(w.src) : null]];
        return pairs.some(([, v]) => v != null) ? table(pairs, "", true) : null;
    };
    const boxPairs = (o) => [["x", num(o.x, 0)], ["y", num(o.y, 0)], ["w", num(o.w, 0)], ["h", num(o.h, 0)]];
    // A stack of layers as Lua (null when the scene or puzzle keeps the default two).
    F.layersLua = function (layers, ind) {
        if (!layers || !layers.length) return null;
        return "{\n" + layers.map((l) => ind + "    " + layerLua(l, ind + "    ")).join(",\n") + ",\n" + ind + "}";
    };
    function layerLua(l, ind) {
        const pairs = [["id", L(l.id)], ["name", l.name && l.name !== l.id ? L(l.name) : null],
            ["visible", l.visible === false ? "false" : null], ["when", F.conditionLua(l.when)],
            ["opacity", Number(l.opacity) !== 1 && l.opacity !== "" && l.opacity != null ? num(l.opacity, 1) : null],
            ["blend", l.blend && l.blend !== "normal" ? L(l.blend) : null],
            ["offset", Array.isArray(l.offset) && (Number(l.offset[0]) || Number(l.offset[1])) ? numList(l.offset) : null],
            ["warp", F.warpLua(l.warp)], ["clickthrough", l.clickthrough ? "true" : null], ["blocks", l.blocks ? "true" : null],
            ["picture", l.picture ? L(l.picture) : null], ["frame", l.picture ? frameLua(l.frame) : null], ["color", l.color ? L(l.color) : null]];
        for (const x of F.extensions) if (x.layerPairs) x.layerPairs(l, pairs);
        const places = l.places_lua || null;
        if (places) pairs.push(["places", places]);
        if (l.group) pairs.push(["layers", F.layersLua(l.layers, ind) || "{}"]);
        return table(pairs, ind, !l.group && !places);
    }
    // A puzzle's settings from the kit's options (only those changed from their defaults).
    function optionPairs(z) {
        const out = [];
        const shown = new Set(Kit.BEHAVIOR.concat(Kit.optionsShown(z)).map((o) => o[0]));
        for (const [k, , type, d] of Kit.BEHAVIOR.concat(Kit.OPTIONS[z.kind] || [])) {
            if (!shown.has(k)) continue;
            const v = z[k];
            if (v === undefined || v === null || v === "" || v === d) continue;
            if (type === "number" && Number(v) === Number(d)) continue;
            if (k === "match_on_wrong" && z.on_wrong.length) continue;
            out.push([Kit.ENGINE_NAME[k] || k, type === "yesno" ? (v ? "true" : "false") : type === "number" ? num(v, d) : L(v)]);
        }
        const sounds = soundsLua(z.sounds);
        if (sounds) out.push(["sounds", sounds]);
        return out;
    }
    function soundsLua(o) {
        const pairs = Kit.SOUND_EVENTS.filter((e) => o && o[e]).map((e) => [e, L(o[e])]);
        return pairs.length ? table(pairs, "", true) : null;
    }
    function lookLua(o) {
        return [["picture", o.picture ? L(o.picture) : null], ["frame", frameLua(o.frame)], ["shape", o.shape ? L(o.shape) : null],
            ["color", colorLua(o.color)], ["label", o.no_label ? "false" : o.label ? L(o.label) : null],
            ["size", o.size === "" || o.size == null ? null : num(o.size, 15)], ["text_color", colorLua(o.text_color)],
            ["offset", Array.isArray(o.offset) && (Number(o.offset[0]) || Number(o.offset[1])) ? numList(o.offset) : null], ["warp", F.warpLua(o.warp)]];
    }
    // A puzzle's layout: the parts it moves or restyles, each with only what it changes.
    F.layoutLua = function (z, ind) {
        const parts = [];
        for (const id of Object.keys(z.layout || {}).sort()) {
            const o = z.layout[id] || {};
            const pairs = [];
            for (const k of ["x", "y", "w", "h"]) if (typeof o[k] === "number" && Number.isFinite(o[k])) pairs.push([k, num(o[k], 0)]);
            pairs.push(...lookLua(o), ["hidden", o.hidden ? "true" : null], ["layer", o.layer ? L(o.layer) : null],
                ["press", o.press ? L(o.press) : null], ["release_ms", Number(o.release_ms) > 0 ? num(o.release_ms, 0) : null], ["sounds", soundsLua(o.sounds)],
                ["marks", o.no_marks ? "false" : null]);
            const states = Object.keys(o.looks || {}).filter((st) => Kit.STATES.includes(st) && lookLua(o.looks[st]).some(([, v]) => v != null))
                .map((st) => [st, table(lookLua(o.looks[st]), "", true)]);
            if (states.length) pairs.push(["looks", table(states, ind + "        ")]);
            if (pairs.some(([, v]) => v != null && v !== "")) parts.push([id, table(pairs, ind + "    ", !states.length)]);
        }
        return parts.length ? table(parts, ind) : null;
    };

    // A scene's or facing's layers and places as Lua: places on a layer the maker made go in that layer's `places`.
    function viewLua(p, layers, places, ind) {
        const own = new Map(F.allLayers(layers).filter((l) => !l.group && !Kit.DEFAULT_LAYERS.scene.some((d) => d.id === l.id)).map((l) => [l.id, []]));
        const rest = [];
        for (const pl of places) (own.has(pl.layer) ? own.get(pl.layer) : rest).push(pl);
        const copy = (xs) => xs.map((l) => Object.assign({}, l, { layers: copy(l.layers || []),
            places_lua: own.has(l.id) && own.get(l.id).length ? list(own.get(l.id).map((pl) => placeLua(p, pl, ind + "            ")), ind + "        ") : null }));
        return { layers: F.layersLua(copy(layers), ind), places: rest.length ? list(rest.map((pl) => placeLua(p, pl, ind + "    ")), ind) : null };
    }

    function placeLua(p, pl, ind) {
        const pairs = [["id", L(pl.id)], ["label", pl.label ? L(pl.label) : null]];
        if (pl.poly && pl.poly.length >= 6) pairs.push(["poly", "{ " + pl.poly.map((v) => Math.round(v)).join(", ") + " }"]);
        else pairs.push(["rect", "{ " + (pl.rect || [0, 0, 0, 0]).map((v) => Math.round(v)).join(", ") + " }"]);
        pairs.push(["shape", pl.kind ? L(pl.kind) : null], ["color", colorLua(pl.color)], ["draw", pl.draw ? "true" : null],
            ["picture", pl.picture ? L(pl.picture) : null], ["sound", pl.sound ? L(pl.sound) : null],
            ["frame", frameLua(pl.frame)], ["warp", F.warpLua(pl.warp)],
            ["when", F.conditionLua(pl.when)], ["look", pl.look ? L(pl.look) : null]);
        for (const x of F.extensions) if (x.placePairs) x.placePairs(pl, pairs);
        const c = pl.click;
        let pointer = pl.pointer || null;
        if (c.length === 1 && c[0].kind === "go" && c[0].scene) {
            pairs.push(["go", c[0].facing ? "{ " + L(c[0].scene) + ", " + L(c[0].facing) + " }" : L(c[0].scene)]);
        } else if (c.length === 1 && c[0].kind === "zoom" && c[0].scene) {
            pairs.push(["zoom", L(c[0].scene)]);
        } else if (c.length === 1 && c[0].kind === "talk" && c[0].conversation) {
            pairs.push(["talk", L(c[0].conversation)]);
        } else if (c.length === 1 && c[0].kind === "give" && c[0].item) {
            pairs.push(["take", L(c[0].item)]);
        } else if (c.length === 1 && c[0].kind === "puzzle" && c[0].puzzle) {
            pairs.push(["puzzle", "function(place) PUZZLES[" + L(c[0].puzzle) + "]() end"]);
        } else if (c.length > 0) {
            // (A place that gives an item is gone once it is carried, however it was given.)
            const given = c.find((s) => s.kind === "give" && s.item);
            if (given) pairs.push(["take", L(given.item)]);
            pairs.push(["on_click", F.stepsLua(p, c, "place", ind + "    ")]);
            if (!pointer) pointer = SIMPLE_POINTER[c[0].kind] || null;
        }
        pairs.push(["pointer", pointer ? L(pointer) : null]);
        if (pl.uses.length) {
            pairs.push(["use", table(pl.uses.filter((u) => u.item).map((u) => [u.item, F.stepsLua(p, u.steps, "place, item", ind + "        ") || "function() end"]), ind + "    ")]);
        }
        return table(pairs, ind);
    }

    function sayLua(lines, ind) {
        return list(lines.map((l) => {
            const extra = (l.filter ? ", filter = " + L(l.filter) : "") + (l.lids && l.lids.text ? ", id = " + L(l.lids.text) : "");
            if (!l.who && !extra) return L(l.text);
            return "{ " + L(l.who || "") + ", " + L(l.text) + extra + " }";
        }), ind);
    }

    // A voice's custom timbre as the package holds it: its settings that are numbers (harmonics a list of them), or
    // null when the voice keeps its preset alone.
    F.timbreCustom = function (c) {
        if (!c || typeof c !== "object") return null;
        const out = {};
        for (const [k, v] of Object.entries(c)) {
            if (k === "harmonics") {
                const mix = (Array.isArray(v) ? v : []).map(Number).filter((x) => isFinite(x));
                if (mix.length) out.harmonics = mix;
            } else if (v !== "" && v != null && isFinite(Number(v))) out[k] = Number(v);
        }
        return Object.keys(out).length ? out : null;
    };
    function voiceLua(v) {
        if (!v || v.on === false) return "false";
        const c = F.timbreCustom(v.custom);
        const custom = c ? table(Object.keys(c).map((k) => [k, k === "harmonics" ? "{ " + c.harmonics.map((x) => num(x, 0)).join(", ") + " }" : num(c[k], 0)]), "", true) : null;
        return table([["pitch", num(v.pitch, 200)], ["speed", num(v.speed, 1)], ["timbre", L(v.timbre || "soft")],
            ["variation", num(v.variation, 0.3)], ["volume", num(v.volume, 90)], ["custom", custom]], "", true);
    }

    // tried: the puzzle is the one a trial package tries, so its own steps give way to the trial's (F.trial).
    function puzzleLua(p, z, tried) {
        const pairs = [["id", L(z.id)], ["title", z.title ? L(z.title) : null], ["prompt", z.prompt ? L(z.prompt) : null],
            ["picture", z.picture ? L(z.picture) : null], ["color", colorLua(z.color)], ["leave", z.leave === false ? "false" : null],
            ["wrong_text", z.wrong_text ? L(z.wrong_text) : null], ["solved_text", z.solved_text ? L(z.solved_text) : null],
            ["hints", z.hints.filter((x) => String(x).trim()).length ? "{ " + z.hints.filter((x) => String(x).trim()).map((x) => L(x)).join(", ") + " }" : null]];
        const pieceLua = (x) => (typeof x === "string" ? L(x) : table([["id", L(x.id)], ["label", L(x.label || x.id)], ["picture", x.picture ? L(x.picture) : null], ["shape", x.shape ? L(x.shape) : null], ["color", colorLua(x.color)]], "", true));
        const strList = (xs) => "{ " + xs.map((x) => L(x)).join(", ") + " }";
        if (z.kind === "code") {
            pairs.push(["answer", L(z.answer)], ["symbols", L(z.symbols || "0123456789")], ["length", z.length > 0 ? num(z.length, 0) : null]);
            if (z.input === "keys" && z.keys.length) pairs.push(["keys", "{ " + z.keys.map((k) => table([["symbol", L(k.id)], ["label", k.label && k.label !== k.id ? L(k.label) : null],
                ["picture", k.picture ? L(k.picture) : null], ["color", colorLua(k.color)]], "", true)).join(", ") + " }"]);
        } else if (z.kind === "order") {
            pairs.push(["pieces", "{ " + z.pieces.map(pieceLua).join(", ") + " }"], ["answer", strList(z.order_answer)], ["shuffle", z.shuffle === false ? "false" : null]);
        } else if (z.kind === "match") {
            pairs.push(["left", "{ " + z.left.map(pieceLua).join(", ") + " }"], ["right", "{ " + z.right.map(pieceLua).join(", ") + " }"],
                ["pairs", "{ " + z.pairs.filter((x) => x.left && x.right).map((x) => key(x.left) + " = " + L(x.right)).join(", ") + " }"]);
        } else if (z.kind === "sequence") {
            pairs.push(["buttons", "{ " + z.buttons.map(pieceLua).join(", ") + " }"], ["steps", strList(z.sequence)],
                ["show_ms", num(z.show_ms, 600)], ["time_ms", z.time_ms > 0 ? num(z.time_ms, 0) : null], ["late_text", z.late_text ? L(z.late_text) : null]);
        } else if (z.kind === "custom") {
            if (z.draw_lua) pairs.push(["draw", "function(p, draw)\n" + indent(z.draw_lua, "            ") + "\n        end"]);
            if (z.tick_lua) pairs.push(["tick", "function(p, ms)\n" + indent(z.tick_lua, "            ") + "\n        end"]);
        }
        pairs.push(...optionPairs(z));
        if (F.isPresetKind(z.kind)) {
            const own = KitPanel.values(z);
            const ids = new Set(own.map(([k]) => k));
            for (let i = pairs.length - 1; i >= 0; i--) if (ids.has(pairs[i][0])) pairs.splice(i, 1);
            for (const [k, v] of own) pairs.push([k, F.luaValue(v)]);
        }
        pairs.push(["layout", F.layoutLua(z, "        ")]);
        const whenP = (c) => (c && c.terms && c.terms.length ? "function(p) return " + F.conditionExpr(c) + " end" : null);
        if (z.decor.length) pairs.push(["decor", list(z.decor.map((d) => table([["id", d.id ? L(d.id) : null], ...boxPairs(d), ...lookLua(d).filter(([k]) => k !== "offset"),
            ["over", d.over ? "true" : null], ["layer", d.layer ? L(d.layer) : null], ["when", whenP(d.when)]], "", true)), "        ")]);
        if (z.spots.length) pairs.push(["spots", list(z.spots.map((sp) => table([["id", L(sp.id)], ...boxPairs(sp), ["pointer", sp.pointer ? L(sp.pointer) : null],
            ["layer", sp.layer ? L(sp.layer) : null], ["when", whenP(sp.when)], ["act", F.stepsLua(p, sp.steps, "p", "            ")]], "            ")), "        ")]);
        pairs.push(["layers", F.layersLua(z.layers, "        ")]);
        const settingsLua = (o) => table(Object.keys(o || {}).filter((k) => o[k] !== undefined && o[k] !== "" && o[k] !== null).map((k) => [k, F.tuneLua(k, o[k])]), "", true);
        const levelIds = Object.keys(z.levels || {}).filter((id) => Object.keys(z.levels[id] || {}).length);
        if (levelIds.length) pairs.push(["levels", table(levelIds.map((id) => [id, settingsLua(z.levels[id])]), "        ")]);
        if (Object.keys(z.easier || {}).length) pairs.push(["easier", settingsLua(z.easier)]);
        if (tried) {
            pairs.push(["enter", "function(p) TRY.enter(p) end"], ["on_solve", "function(p) TRY.solved(p) end"],
                ["on_leave", "function(p) TRY.left(p) end"], ["on_wrong", "function(p) TRY.wrong(p) end"]);
        } else {
            pairs.push(["on_solve", F.stepsLua(p, z.on_solve, "p", "        ")], ["on_leave", F.stepsLua(p, z.on_leave, "p", "        ")],
                ["on_wrong", F.stepsLua(p, z.on_wrong, "p", "        ")]);
        }
        if (z.kind === "make") return "PUZZLES[" + L(z.id) + "] = function()\n    " + KitBase().openLua(z, table(pairs, "    ")) + "\nend";
        const kind = F.PUZZLE_KINDS.includes(z.kind) || F.isPresetKind(z.kind) ? z.kind : "code";
        return "PUZZLES[" + L(z.id) + "] = function()\n    neo.puzzle" + (/^[A-Za-z_][A-Za-z0-9_]*$/.test(kind) ? "." + kind : "[" + L(kind) + "]") + "(" + table(pairs, "    ") + ")\nend";
    }
    function indent(code, ind) { return String(code).split("\n").map((l) => ind + l).join("\n"); }

    // trial (optional): { puzzle, level, easier }, for a package that tries one puzzle alone (F.trial).
    F.compileLua = function (p, trial) {
        const out = [];
        out.push("-- " + (p.game.title || p.game.id) + ": made by the Krolmeister NEO Editor from " + F.PROJECT_FILE + ".");
        if (trial) out.push("-- A trial of the puzzle " + trial.puzzle + " alone, written by the editor's Try button.");
        else out.push("-- Written again on every save: change the project in the editor, and write Lua of your own in scripts/.");
        out.push("local PUZZLES = {}");
        if (KitBase() && KitBase().usesHelper(p)) out.push(KitBase().HELPER_LUA);
        if (trial) out.push("local TRY = {}");
        out.push("");
        for (const c of p.characters) {
            out.push("neo.character(" + L(c.id) + ", " + table([["name", L(c.name || c.id)], ["color", colorLua(c.color)],
                ["filter", c.filter ? L(c.filter) : null], ["shape", c.shape ? L(c.shape) : null], ["picture", c.picture ? L(c.picture) : null],
                ["voice", voiceLua(c.voice)]], "") + ")");
        }
        for (const it of p.items) {
            const use = it.combine.filter((c) => c.with).map((c) => [c.with, F.stepsLua(p, c.steps, "item, held", "        ") || "function() end"]);
            out.push("neo.item(" + L(it.id) + ", " + table([["name", L(it.name || it.id)], ["picture", it.picture ? L(it.picture) : null],
                ["icon", it.icon ? L(it.icon) : null], ["color", colorLua(it.color)], ["look", it.look ? L(it.look) : null], ["read", it.read ? L(it.read) : null],
                ["use", use.length ? table(use, "    ") : null], ...F.extensions.filter((x) => x.itemPairs).flatMap((x) => x.itemPairs(p, it))], "") + ")");
        }
        out.push("");
        for (const s of p.scenes) {
            const pairs = [["title", s.title ? L(s.title) : null], ["color", colorLua(s.color)], ["music", s.music ? L(s.music) : null],
                ["back", s.back === "none" ? "false" : (s.back ? L(s.back) : null)], ["turn", s.turn === false ? "false" : null],
                ["on_enter", F.stepsLua(p, s.on_enter, "def", "    ")], ["on_leave", F.stepsLua(p, s.on_leave, "", "    ")]];
            if (s.facings.length === 0) {
                pairs.push(["picture", s.picture ? L(s.picture) : null], ["description", s.description ? L(s.description) : null]);
            } else {
                pairs.push(["description", s.description ? L(s.description) : null]);
                pairs.push(["start_facing", s.start_facing ? L(s.start_facing) : null]);
                pairs.push(["facings", list(s.facings.map((f) => { const v = viewLua(p, f.layers, f.places, "            "); const fp = [["id", L(f.id)], ["picture", f.picture ? L(f.picture) : null],
                    ["description", f.description ? L(f.description) : null], ["color", colorLua(f.color)], ["layers", v.layers],
                    ["places", v.places]]; for (const x of F.extensions) if (x.facingPairs) x.facingPairs(p, s, f, fp); return table(fp, "        "); }), "    ")]);
            }
            const sv = viewLua(p, s.layers, s.places, "    ");
            pairs.push(["layers", sv.layers], ["places", sv.places]);
            for (const x of F.extensions) if (x.scenePairs) x.scenePairs(p, s, pairs);
            out.push("neo.scene(" + L(s.id) + ", " + table(pairs, "") + ")");
            out.push("");
        }
        for (const cv of p.conversations) {
            const nodes = cv.nodes.map((n) => {
                const replies = n.replies.map((r) => {
                    const rp = [[null, L(r.text)], ["id", r.lids && r.lids.text ? L(r.lids.text) : null], ["once", r.once ? "true" : null], ["quiet", r.quiet ? "true" : null],
                        ["when", F.conditionLua(r.when)], ["say", r.say.length ? sayLua(r.say, "                    ") : null],
                        ["run", F.stepsLua(p, r.steps, "", "                    ")], ["go", r.go ? L(r.go) : null], ["done", r.done ? "true" : null]];
                    return table(rp, "                ");
                });
                return [n.id, table([["say", n.say.length ? sayLua(n.say, "            ") : null], ["run", F.stepsLua(p, n.steps, "", "            ")],
                    ["go", n.go ? L(n.go) : null], ["replies", replies.length ? list(replies, "            ") : null]], "        ")];
            });
            out.push("neo.conversation(" + L(cv.id) + ", " + table([["with", cv.with ? L(cv.with) : null], ["start", L(cv.start || (cv.nodes[0] && cv.nodes[0].id) || "")],
                ["picture", cv.picture ? L(cv.picture) : null], ["on_end", F.stepsLua(p, cv.on_end, "", "    ")],
                ["nodes", table(nodes, "    ")]], "") + ")");
            out.push("");
        }
        for (const z of p.puzzles) { out.push(puzzleLua(p, z, trial && z.id === trial.puzzle)); out.push(""); }
        for (const x of F.extensions) if (x.compileLua) x.compileLua(p, out, trial);
        for (const h of p.handlers) if (h.name) out.push("neo.on(" + L(h.name) + ", " + (F.stepsLua(p, h.steps, "", "") || "function() end") + ")");
        if (p.hints.length) {
            out.push("neo.hints(" + list(p.hints.map((h) => table([["when", F.conditionLua(h.when)], ["text", L(h.text)]], "    ", true)), "") + ")");
        }
        const starts = [];
        for (const f of p.flags) if (f.name && f.initial) starts.push("    neo.flag[" + L(f.name) + "] = true");
        for (const v of p.vars) if (v.name && v.initial !== "" && v.initial != null) starts.push("    neo.var[" + L(v.name) + "] = " + value(v.initial));
        if (!trial) for (const l of p.game.on_start.length ? F.stepsLua(p, p.game.on_start, "", "").split("\n").slice(1, -1) : []) starts.push(l);
        if (starts.length) out.push("neo.on_start(function()\n" + starts.join("\n") + "\nend)");
        out.push("");
        if (!trial) {
            for (const s of p.scripts) out.push("neo.include(" + L(s) + ")");
            return out.join("\n") + "\n";
        }
        // (In a trial, the scripts define what they define, but what they would do at the start is left out.)
        if (p.scripts.length) {
            out.push("local game_on_start = neo.on_start");
            out.push("neo.on_start = function() end");
            for (const s of p.scripts) out.push("neo.include(" + L(s) + ")");
            out.push("neo.on_start = game_on_start");
            out.push("");
        }
        out.push(trialLua(p, trial));
        return out.join("\n") + "\n";
    };

    // ── a trial: one puzzle tried alone ────────────────────────────────────────
    // The words a trial says: what became of the try.
    F.TRIAL_SAYS = { solved: "Solved", skipped: "Solved (skipped)", left: "Left", wrong: "Wrong" };
    F.trialScene = (p) => F.freshId(p.scenes.map((s) => s.id), "try-puzzle");
    // The level a trial plays at: the one asked for if the game has it, else the game's default.
    F.trialLevel = function (p, level) {
        const levels = F.levelsOf(p.game);
        if (!levels.length) return "";
        if (levels.some((l) => l.id === level)) return level;
        return levels.some((l) => l.id === p.game.level_default) ? p.game.level_default : levels[0].id;
    };
    function trialLua(p, trial) {
        const z = p.puzzles.find((x) => x.id === trial.puzzle);
        const id = L(trial.puzzle);
        const W = Number(p.game.scene[0]) || 1280, H = Number(p.game.scene[1]) || 720;
        const says = F.TRIAL_SAYS;
        const lines = [
            "-- The trial: the puzzle opens at once; solved or left, what became of it is said and it opens again fresh.",
            "-- A wrong try is said, and the puzzle stays open, as in the game. The puzzle's own steps do not run.",
            "function TRY.open()",
            "    neo.flag[" + L("solved." + trial.puzzle) + "] = nil",
            "    PUZZLES[" + id + "]()",
            "end",
            "function TRY.enter(p)",
            "    local wrong = p.wrong",
            "    p.wrong = function(text)",
            "        TRY.wrong_text = text",
            "        wrong(text)",
            "    end",
            "end",
            "function TRY.solved(p)",
            "    neo.say(\"narrator\", p.skipped and " + L(says.skipped) + " or " + L(says.solved) + ")",
            "    TRY.open()",
            "end",
            "function TRY.left(p)",
            "    neo.say(\"narrator\", " + L(says.left) + ")",
            "    TRY.open()",
            "end",
            "function TRY.wrong(p)",
            "    local text = TRY.wrong_text or p.def.wrong_text",
            "    TRY.wrong_text = nil",
            "    neo.say(\"narrator\", text and (" + L(says.wrong + ": ") + " .. text) or " + L(says.wrong) + ")",
            "end",
            "neo.scene(" + L(F.trialScene(p)) + ", {",
            "    title = " + L("Trying " + ((z && z.title) || trial.puzzle)) + ",",
            "    color = \"night\",",
            "    description = " + L("Trying the puzzle " + trial.puzzle + " alone.") + ",",
            "    places = {",
            "        { id = \"again\", label = \"Open the puzzle again\", rect = { " + [Math.round(W / 2 - 130), Math.round(H / 2 - 40), 260, 80].join(", ") + " }, shape = \"panel\", pointer = \"use\",",
            "          on_click = function() TRY.open() end },",
            "    },",
            "})",
            "neo.on_start(function()",
        ];
        if (p.game.access.easier_puzzles) lines.push("    neo.option(\"easier_puzzles\", " + (trial.easier ? "true" : "false") + ")");
        lines.push("    TRY.open()", "end)");
        return lines.join("\n");
    }

    // trial (optional): as F.compileLua's. view (optional): { graybox, sketch_only }, how Play shows the game (a
    // trial carries its own).
    F.compileManifest = function (p, trial, view) {
        view = trial || view || {};
        const g = p.game;
        const m = { format: "krolmeister-neo", api: F.API, engine: "neo", id: g.id, title: g.title, version: g.version };
        if (g.year) m.year = Number(g.year) || g.year;
        if (g.maker) m.maker = g.maker;
        if (g.icon) m.icon = g.icon;
        m.screen = [Number(g.screen[0]) || 1280, Number(g.screen[1]) || 800];
        m.scene = [Number(g.scene[0]) || m.screen[0], Number(g.scene[1]) || m.screen[1] - 80];
        m.start = g.start.facing ? [g.start.scene, g.start.facing] : g.start.scene;
        m.main = F.MAIN_SCRIPT;
        m.seed = Number(g.seed) || 1;
        const pv = g.player.voice || {};
        m.player = { name: g.player.name || "You" };
        if (g.player.color) m.player.color = g.player.color;
        m.player.voice = pv.on === false ? false : { pitch: Number(pv.pitch) || 240, speed: Number(pv.speed) || 1, timbre: pv.timbre || "soft", variation: Number(pv.variation) || 0.3, volume: Number(pv.volume) || 90 };
        if (m.player.voice && F.timbreCustom(pv.custom)) m.player.voice.custom = F.timbreCustom(pv.custom);
        if (g.clock.on) m.clock = { start_day: Number(g.clock.start_day) || 1, start: g.clock.start || "09:00", minutes_per_second: Number(g.clock.minutes_per_second) || 0, hours: Number(g.clock.hours) === 24 ? 24 : 12 };
        if (g.take_sound) m.take_sound = g.take_sound;
        if (g.hints) m.hints = true;
        if (g.hint_voice) m.hint_voice = g.hint_voice;
        if (Number(g.hint_cost_ms) > 0) m.hint_cost_ms = Number(g.hint_cost_ms);
        if (g.babble === false) m.babble = false;
        if (g.captions_wait_for_click) m.captions_wait_for_click = true;
        if (g.graybox || view.graybox) m.graybox = true;
        if (view.sketch_only) m.sketch_only = true;
        const sprites = g.sprites.filter((x) => x.name && x.picture);
        if (sprites.length) {
            m.sprites = {};
            for (const x of sprites) {
                m.sprites[x.name] = { picture: x.picture, frame_w: Number(x.frame_w) || 1, frame_h: Number(x.frame_h) || 1 };
                if (Number(x.frames) > 0) m.sprites[x.name].frames = Number(x.frames);
                if (Number(x.ms) > 0) m.sprites[x.name].ms = Number(x.ms);
                if (x.loop === false) m.sprites[x.name].loop = false;
            }
        }
        if (g.checkpoint_at_start === false) m.checkpoint_at_start = false;
        const levels = F.levelsOf(g);
        if (levels.length) {
            m.difficulty = { levels, default: levels.some((l) => l.id === g.level_default) ? g.level_default : levels[0].id };
            m.difficulty.menu = g.level_menu === "hidden" ? false : (g.level_menu || "show");
        }
        const access = F.STOCK_OPTIONS.filter((id) => g.access[id]).concat(F.ownOptionsOf(g));
        if (access.length) m.accessibility = access;
        for (const x of F.extensions) if (x.compileManifest) x.compileManifest(p, m, trial);
        if (g.extra && String(g.extra).trim()) {
            try { Object.assign(m, JSON.parse(g.extra)); } catch (e) { /* reported by the checks */ }
        }
        if (trial) {
            // (A game of its own, so that the game's saves and options are left alone; one level, so no choice.)
            const z = p.puzzles.find((x) => x.id === trial.puzzle);
            m.id = (g.id || "game") + "-try";
            m.title = (g.title || g.id) + ": trying " + ((z && z.title) || trial.puzzle);
            m.start = F.trialScene(p);
            m.checkpoint_at_start = false;
            const level = F.trialLevel(p, trial.level);
            if (level) m.difficulty = { levels: levels.filter((l) => l.id === level), default: level, menu: false };
        }
        return m;
    };

    // A trial package's files: [[path, Uint8Array], ...], as F.packageMembers. trial: { puzzle, level, easier }.
    F.trialMembers = function (p, files, trial) {
        const out = [["manifest.json", enc.encode(JSON.stringify(F.compileManifest(p, trial), null, 2) + "\n")],
            [F.MAIN_SCRIPT, enc.encode(F.compileLua(p, trial))]];
        for (const [path, data] of F.packageMembers(p, files)) if (!F.isGenerated(path)) out.push([path, data]);
        return out;
    };
    F.trialName = (p, trial) => (p.game.id || "game") + "-try-" + String(trial.puzzle).replace(/[^A-Za-z0-9_.-]+/g, "-") + ".krolpkg";

    // Difficulty levels, one a line: "id | Name | what it changes"; the game's own accessibility options, one a
    // line: "id | Name | on" (on: on until the player turns it off).
    F.STOCK_OPTIONS = ["no_timers", "countdown_number", "easier_puzzles", "caption_hold", "caption_speed"];
    function lines(text) {
        return String(text || "").split("\n").map((l) => l.split("|").map((x) => x.trim())).filter((f) => f[0]);
    }
    F.levelsOf = function (g) {
        return lines(g.levels).map((f) => {
            const l = { id: f[0], name: f[1] || f[0] };
            if (f[2]) l.about = f[2];
            return l;
        });
    };
    F.ownOptionsOf = function (g) {
        return lines(g.access_own).map((f) => {
            const o = { id: f[0], name: f[1] || f[0] };
            if (/^(on|true|yes)$/i.test(f[2] || "")) o.default = true;
            return o;
        });
    };

    // ── files ──────────────────────────────────────────────────────────────────
    const enc = new TextEncoder();
    F.isGenerated = (path) => path === "manifest.json" || path === F.MAIN_SCRIPT;
    // Files a package leaves out: the editor's own (its inspector's authoring/ folder too), the maker's tools and
    // tests, hidden files, built packages.
    F.leftOut = (path) => path === F.PROJECT_FILE || /(^|\/)\./.test(path) || /^(tests|build|authoring|__pycache__)\//.test(path) ||
        /\.(py|pyc|krolpkg|md|txt|psd|xcf|kra|blend)$/i.test(path) || F.extensions.some((x) => x.leftOut && x.leftOut(path));

    // The project's generated files: {path: text}.
    // view (optional): as F.compileManifest's.
    F.generated = function (p, view) {
        return { "manifest.json": JSON.stringify(F.compileManifest(p, null, view), null, 2) + "\n", [F.MAIN_SCRIPT]: F.compileLua(p) };
    };

    // A package's members, in order (manifest first): [[path, Uint8Array], ...]. files: {path: Uint8Array}.
    F.packageMembers = function (p, files, view) {
        const gen = F.generated(p, view);
        const out = [["manifest.json", enc.encode(gen["manifest.json"])], [F.MAIN_SCRIPT, enc.encode(gen[F.MAIN_SCRIPT])]];
        for (const path of Object.keys(files).sort()) {
            if (F.isGenerated(path) || F.leftOut(path)) continue;
            out.push([path, files[path]]);
        }
        return out;
    };
    F.packageName = (p) => (p.game.id || "game") + ".krolpkg";

    // ── checks ─────────────────────────────────────────────────────────────────
    // [{level: "error" | "warning" | "note", text, where}]. files: {path: Uint8Array | string}.
    F.validate = function (p, files) {
        files = files || {};
        const out = [];
        const add = (level, text, where) => out.push({ level, text, where: where || null });
        const ids = (xs, k) => new Set(xs.map((x) => x[k || "id"]));
        const scenes = new Map(p.scenes.map((s) => [s.id, s]));
        const items = ids(p.items), convs = new Map(p.conversations.map((c) => [c.id, c])), puzzles = ids(p.puzzles);
        const chars = ids(p.characters), journal = ids(p.journal), tasks = ids(p.tasks), handlers = ids(p.handlers, "name");
        const declaredFlags = ids(p.flags, "name"), declaredVars = ids(p.vars, "name");
        const fileSet = new Set(Object.keys(files).map((f) => f.toLowerCase()));
        const has = (path) => fileSet.has(String(path).toLowerCase());
        const g = p.game;

        // The game.
        if (!/^[a-z0-9]+(-[a-z0-9]+)*$/.test(g.id || "")) add("error", "The game's id must be lower case letters and digits, with - between words.", { kind: "game" });
        if (!g.title) add("error", "The game has no title.", { kind: "game" });
        if (!/^\d+\.\d+\.\d+$/.test(g.version || "")) add("warning", "The version is usually three numbers, as 1.0.0.", { kind: "game" });
        if (!g.start.scene) add("error", "The game has no start scene.", { kind: "game" });
        else if (!scenes.has(g.start.scene)) add("error", "The start scene '" + g.start.scene + "' does not exist.", { kind: "game" });
        else if (g.start.facing && !scenes.get(g.start.scene).facings.some((f) => f.id === g.start.facing)) add("error", "The start facing '" + g.start.facing + "' is not a facing of " + g.start.scene + ".", { kind: "game" });
        if (g.icon && !has(g.icon)) add("error", "The icon " + g.icon + " is missing.", { kind: "game" });
        if (g.take_sound && !has(g.take_sound)) add("error", "The take sound " + g.take_sound + " is missing.", { kind: "game" });
        if (g.hint_voice && g.hint_voice !== "narrator" && g.hint_voice !== "player" && !chars.has(g.hint_voice)) add("error", "The hint voice '" + g.hint_voice + "' is not a character.", { kind: "game" });
        if (g.extra && String(g.extra).trim()) { try { JSON.parse(g.extra); } catch (e) { add("error", "The extra manifest settings are not valid JSON: " + e.message, { kind: "game" }); } }
        const levelIds = F.levelsOf(g).map((l) => l.id);
        if (new Set(levelIds).size !== levelIds.length) add("error", "Two difficulty levels have the same id.", { kind: "game" });
        if (levelIds.length && g.level_default && !levelIds.includes(g.level_default)) add("error", "The default difficulty '" + g.level_default + "' is not one of the levels.", { kind: "game" });
        const optionIds = F.STOCK_OPTIONS.filter((id) => g.access[id]).concat(F.ownOptionsOf(g).map((o) => o.id));
        if (new Set(optionIds).size !== optionIds.length) add("error", "Two accessibility options have the same id.", { kind: "game" });

        // Ids: present, unique, of plain letters.
        const idRule = /^[A-Za-z0-9_.-]+$/;
        for (const [kind, xs, k] of [["scene", p.scenes, "id"], ["item", p.items, "id"], ["character", p.characters, "id"], ["conversation", p.conversations, "id"],
            ["puzzle", p.puzzles, "id"], ["flag", p.flags, "name"], ["variable", p.vars, "name"], ["journal entry", p.journal, "id"], ["task", p.tasks, "id"], ["handler", p.handlers, "name"]]) {
            const seen = new Set();
            for (const x of xs) {
                const id = x[k];
                const where = { kind: kind === "journal entry" ? "journal" : kind === "variable" ? "flags" : kind === "flag" ? "flags" : kind === "task" ? "tasks" : kind === "handler" ? "handlers" : kind, id };
                if (!id) add("error", "A " + kind + " has no id.", where);
                else if (!idRule.test(id)) add("error", "The " + kind + " id '" + id + "' has letters other than A-Z, 0-9, _ . -", where);
                else if (seen.has(id)) add("error", "Two " + kind + "s share the id '" + id + "'.", where);
                seen.add(id);
            }
        }
        if (chars.has("player") || chars.has("narrator")) add("error", "'player' and 'narrator' are kept for the player and the narrator; name the character otherwise.", { kind: "character" });

        // Assets.
        const picture = (path, where, what) => {
            if (!path || g.sprites.some((x) => x.name === path)) return;
            if (!F.PICTURE_EXT.test(path)) add("error", (what || "The picture") + " " + path + " is not a PNG.", where);
            else if (!has(path)) add("warning", (what || "The picture") + " " + path + " is missing; the sketch is drawn instead.", where);
        };
        const sound = (path, where) => {
            if (!path) return;
            if (!F.SOUND_EXT.test(path)) add("error", "The sound " + path + " is not Ogg Vorbis or WAVE.", where);
            else if (!has(path)) add("error", "The sound " + path + " is missing.", where);
        };
        if (g.icon && !F.PICTURE_EXT.test(g.icon)) add("error", "The icon must be a PNG.", { kind: "game" });

        const W = Number(g.scene[0]) || 1280, H = Number(g.scene[1]) || 720;
        for (const s of p.scenes) {
            const w = { kind: "scene", id: s.id };
            if (s.facings.length === 0) picture(s.picture, w);
            if (s.facings.length === 0 && !s.picture && !s.description && !(s.panorama && (s.panorama.picture || s.panorama.faces)) && !s.model) add("note", "Scene " + s.id + " has neither a picture nor a description.", w);
            sound(s.music, w);
            if (s.back && s.back !== "none" && !scenes.has(s.back)) add("error", "Scene " + s.id + " goes back to '" + s.back + "', which does not exist.", w);
            if (s.start_facing && !s.facings.some((f) => f.id === s.start_facing)) add("error", "Scene " + s.id + " starts at facing '" + s.start_facing + "', which it does not have.", w);
            const fseen = new Set();
            for (const f of s.facings) {
                if (!f.id) add("error", "A facing of scene " + s.id + " has no id.", w);
                else if (fseen.has(f.id)) add("error", "Scene " + s.id + " has two facings named '" + f.id + "'.", w);
                fseen.add(f.id);
                picture(f.picture, Object.assign({ facing: f.id }, w));
            }
            const views = [{ facing: "", places: s.places }].concat(s.facings.map((f) => ({ facing: f.id, places: f.places })));
            const pseen = new Set();
            for (const v of views) {
                for (const pl of v.places) {
                    const pw = Object.assign({ facing: v.facing, place: pl.id }, w);
                    if (!pl.id) add("error", "A click place in scene " + s.id + " has no id.", pw);
                    else if (pseen.has(pl.id)) add("error", "Scene " + s.id + " has two click places named '" + pl.id + "'.", pw);
                    pseen.add(pl.id);
                    if (pl.poly && pl.poly.length > 0 && pl.poly.length < 6) add("error", "The polygon of " + pl.id + " has fewer than three points.", pw);
                    const box = pl.poly && pl.poly.length >= 6 ? polyBox(pl.poly) : pl.rect;
                    if (!box || box[2] <= 0 || box[3] <= 0) add("error", "Click place " + pl.id + " has no area.", pw);
                    else if (box[0] + box[2] <= 0 || box[1] + box[3] <= 0 || box[0] >= W || box[1] >= H) add("warning", "Click place " + pl.id + " lies outside the scene.", pw);
                    picture(pl.picture, pw, "The place's picture");
                    sound(pl.sound, pw);
                    if (!pl.label && !pl.picture) add("note", "Click place " + pl.id + " has no label (a sketch shows it unnamed).", pw);
                    if (pl.click.length === 0 && !pl.look && pl.uses.length === 0 && !F.extensions.some((x) => x.placeDoes && x.placeDoes(pl))) add("warning", "Click place " + pl.id + " does nothing.", pw);
                    for (const u of pl.uses) if (u.item && !items.has(u.item)) add("error", "Click place " + pl.id + " takes an unknown item '" + u.item + "'.", pw);
                    if (pl.pointer && !F.POINTERS.includes(pl.pointer)) add("error", "Unknown pointer '" + pl.pointer + "'.", pw);
                }
            }
        }
        // Sprite sheets, layers, and the kit's parts, decor and spots.
        const sprites = new Map();
        for (const x of g.sprites) {
            if (!x.name) { add("error", "A sprite sheet has no name.", { kind: "game" }); continue; }
            if (sprites.has(x.name)) add("error", "Two sprite sheets are named '" + x.name + "'.", { kind: "game" });
            sprites.set(x.name, x);
            if (!x.picture) add("error", "The sprite sheet " + x.name + " has no picture.", { kind: "game" });
            else picture(x.picture, { kind: "game" }, "The sprite sheet's picture");
            if (!(Number(x.frame_w) > 0) || !(Number(x.frame_h) > 0)) add("error", "The sprite sheet " + x.name + " needs a frame width and height.", { kind: "game" });
        }
        const look = (o, where, what) => {
            if (!o) return;
            if (o.picture && sprites.has(o.picture)) {
                const sp = sprites.get(o.picture);
                if (o.frame !== "" && o.frame != null && (Number(o.frame) < 1 || (Number(sp.frames) > 0 && Number(o.frame) > Number(sp.frames)))) add("warning", what + ": frame " + o.frame + " is not a frame of " + o.picture + ".", where);
            } else {
                picture(o.picture, where, what + "'s picture");
                if (o.frame !== "" && o.frame != null && o.picture) add("warning", what + " has a frame, but " + o.picture + " is not a sprite sheet.", where);
            }
            if (o.warp && o.warp.quad && !Kit.isQuad(o.warp)) add("error", what + ": four free corners need eight numbers.", where);
        };
        const layerCheck = (layers, where, owner, extraIds) => {
            const all = F.allLayers(layers);
            const ids = new Set(extraIds || []);
            for (const l of all) {
                if (!l.id) add("error", owner + " has a layer with no id.", where);
                else if (ids.has(l.id)) add("error", owner + " has two layers named '" + l.id + "'.", where);
                ids.add(l.id);
                if (Number(l.opacity) < 0 || Number(l.opacity) > 1) add("error", owner + ": the layer " + l.id + "'s opacity must be from 0 to 1.", where);
                if (l.blend && !Kit.BLENDS.includes(l.blend)) add("error", owner + ": unknown blend '" + l.blend + "'.", where);
                look(l, where, owner + ", layer " + l.id);
            }
            return ids;
        };
        const onLayer = (id, ids, where, what) => { if (id && !ids.has(id)) add("error", what + " is on the layer '" + id + "', which does not exist.", where); };
        const defaultIds = (kind) => Kit.DEFAULT_LAYERS[kind].map((l) => l.id);
        for (const s of p.scenes) {
            const w = { kind: "scene", id: s.id };
            const sceneIds = layerCheck(s.layers, w, "Scene " + s.id);
            const views = [{ facing: "", places: s.places, ids: sceneIds }].concat(s.facings.map((f) => {
                const fw = Object.assign({ facing: f.id }, w);
                layerCheck(f.layers, fw, "Facing " + f.id + " of " + s.id, sceneIds);
                return { facing: f.id, places: f.places, ids: new Set(F.allLayers(f.layers).map((l) => l.id)) };
            }));
            for (const v of views) {
                const ids = new Set([...v.ids, ...defaultIds("scene")]);
                for (const pl of v.places) {
                    const pw = Object.assign({ facing: v.facing, place: pl.id }, w);
                    onLayer(pl.layer, ids, pw, "Click place " + pl.id);
                    if ((pl.frame !== "" && pl.frame != null) || (pl.warp && pl.warp.quad)) look({ picture: pl.picture, frame: pl.frame, warp: pl.warp }, pw, "Click place " + pl.id);
                }
            }
        }
        function checkKit(z, w) {
            const W0 = Number(g.scene[0]) || 1280, H0 = Number(g.scene[1]) || 720;
            const parts = new Set(Kit.layout(z, W0, H0).map((x) => x.id));
            const ids = new Set([...(z.layers.length ? layerCheck(z.layers, w, "Puzzle " + z.id) : []), ...defaultIds("puzzle")]);
            if (z.kind === "match" && z.match_on_wrong === "clear" && z.on_wrong.length) add("error", "Puzzle " + z.id + ": 'A wrong pair undoes the pairs joined' cannot go with steps on a wrong try (the engine reads both as on_wrong).", w);
            for (const [id, o] of Object.entries(z.layout || {})) {
                if (!parts.has(id) && !F.isPresetKind(z.kind) && z.kind !== "make") add("warning", "Puzzle " + z.id + " lays out the part '" + id + "', which it does not have.", w);
                if (!o) continue;
                onLayer(o.layer, ids, w, "Puzzle " + z.id + ", part " + id);
                look(o, w, "Puzzle " + z.id + ", part " + id);
                for (const [st, lk] of Object.entries(o.looks || {})) {
                    if (!Kit.STATES.includes(st)) add("error", "Puzzle " + z.id + ", part " + id + ": unknown state '" + st + "'.", w);
                    look(lk, w, "Puzzle " + z.id + ", part " + id + " (" + st + ")");
                }
                for (const e of Kit.SOUND_EVENTS) if (o.sounds && o.sounds[e]) sound(o.sounds[e], w);
                if (o.press === "release_ms" && !(Number(o.release_ms) > 0) && !(Number(z.release_ms) > 0)) add("warning", "Puzzle " + z.id + ", part " + id + " is released after a delay, but has no delay.", w);
            }
            if (z.press === "release_ms" && !(Number(z.release_ms) > 0)) add("warning", "Puzzle " + z.id + " releases its parts after a delay, but has no delay.", w);
            for (const e of Kit.SOUND_EVENTS) if (z.sounds && z.sounds[e]) sound(z.sounds[e], w);
            const seen = new Set();
            z.decor.forEach((d, i) => { onLayer(d.layer, ids, w, "Puzzle " + z.id + ", decor " + (d.id || i + 1)); look(d, w, "Puzzle " + z.id + ", decor " + (d.id || i + 1)); });
            for (const sp of z.spots) {
                if (!sp.id) add("error", "Puzzle " + z.id + " has a spot with no id.", w);
                else if (seen.has(sp.id) || parts.has(sp.id)) add("error", "Puzzle " + z.id + ": the spot id '" + sp.id + "' is taken.", w);
                seen.add(sp.id);
                onLayer(sp.layer, ids, w, "Puzzle " + z.id + ", spot " + sp.id);
                if (!(Number(sp.w) > 0 && Number(sp.h) > 0)) add("error", "Puzzle " + z.id + ": the spot " + sp.id + " has no area.", w);
                if (sp.steps.length === 0) add("warning", "Puzzle " + z.id + ": the spot " + sp.id + " does nothing.", w);
            }
            if (z.kind === "code" && z.input === "keys") {
                const keys = new Set(Kit.keysOf(z).map((k) => k.id));
                if ([...String(z.answer || "")].some((ch) => !keys.has(ch))) add("error", "Puzzle " + z.id + ": the answer uses symbols the keypad does not have.", w);
            }
        }
        for (const it of p.items) {
            const w = { kind: "item", id: it.id };
            picture(it.picture, w);
            for (const c of it.combine) if (c.with && !items.has(c.with)) add("error", "Item " + it.id + " combines with an unknown item '" + c.with + "'.", w);
        }
        for (const c of p.characters) picture(c.picture, { kind: "character", id: c.id });
        for (const z of p.puzzles) {
            const w = { kind: "puzzle", id: z.id };
            picture(z.picture, w);
            if (z.kind === "code" && !z.answer) add("error", "Puzzle " + z.id + " has no answer.", w);
            if (z.kind === "code" && z.input !== "keys" && z.answer && z.symbols && [...String(z.answer)].some((ch) => !String(z.symbols).includes(ch))) add("error", "Puzzle " + z.id + ": the answer uses symbols the dials do not have.", w);
            if (z.kind === "order") {
                const known = new Set(z.pieces.map((x) => (typeof x === "string" ? x : x.id)).concat(z.pieces.map((x) => (typeof x === "string" ? x : x.label))));
                if (z.pieces.length < 2) add("error", "Puzzle " + z.id + " needs two pieces or more.", w);
                if (z.order_answer.length !== z.pieces.length) add("error", "Puzzle " + z.id + ": the answer must list every piece once.", w);
                for (const a of z.order_answer) if (!known.has(a)) add("error", "Puzzle " + z.id + ": '" + a + "' in the answer is not a piece.", w);
            }
            if (z.kind === "match") {
                const L1 = new Set(z.left.map((x) => (typeof x === "string" ? x : x.id))), R1 = new Set(z.right.map((x) => (typeof x === "string" ? x : x.id)));
                if (z.pairs.length === 0) add("error", "Puzzle " + z.id + " has no pairs.", w);
                for (const pr of z.pairs) if (!L1.has(pr.left) || !R1.has(pr.right)) add("error", "Puzzle " + z.id + ": the pair " + pr.left + " = " + pr.right + " names a piece that is not there.", w);
            }
            if (z.kind === "sequence") {
                const B = new Set(z.buttons.map((x) => (typeof x === "string" ? x : x.id)));
                if (z.sequence.length === 0) add("error", "Puzzle " + z.id + " has no steps.", w);
                for (const st of z.sequence) if (!B.has(st)) add("error", "Puzzle " + z.id + ": the step '" + st + "' is not a button.", w);
            }
            const gameLevels = new Set(F.levelsOf(p.game).map((l) => l.id));
            for (const id of Object.keys(z.levels || {})) if (Object.keys(z.levels[id] || {}).length && !gameLevels.has(id)) add("warning", "Puzzle " + z.id + " has settings for the level '" + id + "', which the game does not declare.", w);
            const tuneRows = new Map(F.tuneSettingsOf(z).map((r) => [r[0], r]));
            const tuneCols = Object.keys(z.levels || {}).map((id) => ["level " + id, z.levels[id] || {}]).concat([["Easier", z.easier || {}]]);
            let hintAtOnce = false;
            for (const [col, o] of tuneCols) {
                for (const [k, v] of Object.entries(o)) {
                    if (v === undefined || v === null || v === "") continue;
                    const row = tuneRows.get(k);
                    if (!row) { add("warning", "Puzzle " + z.id + " has the setting '" + k + "' (" + col + "), which is not a setting of a " + z.kind + " puzzle: clear it on the puzzle's page.", w); continue; }
                    if (row[3]) continue;
                    if (row[2] === "number" && typeof v !== "number" && !(v === false && F.TUNE_ZERO_IS_NONE.has(k))) add("error", "Puzzle " + z.id + ": '" + row[1] + "' (" + col + ") must be a number, not '" + v + "'.", w);
                    if (row[2] === "yesno" && typeof v !== "boolean") add("error", "Puzzle " + z.id + ": '" + row[1] + "' (" + col + ") must be yes or no, not '" + v + "'.", w);
                    if (k === "length" && v === 0) add("error", "Puzzle " + z.id + ": 'Steps used' (" + col + ") cannot be 0; leave it blank to use every step.", w);
                    if (k === "hint_at_once" && v === true) hintAtOnce = true;
                }
            }
            if (hintAtOnce && !z.hints.some((x) => String(x).trim())) add("warning", "Puzzle " + z.id + " gives its first hint at once, but has no hints.", w);
            checkKit(z, w);
            if (F.isPresetKind(z.kind)) {
                for (const [level, text] of KitPanel.check(z)) add(level, "Puzzle " + z.id + ": " + text, w);
                for (const o of KitPanel.options(z.kind)) {
                    const v = z.kit[o.id], t = KitPanel.dataType(o);
                    if (typeof v === "string" && v && t === "picture") picture(v, w);
                    if (typeof v === "string" && v && t === "sound") sound(v, w);
                }
            }
            else if (z.kind === "make") { for (const [level, text] of KitBase().check(z)) add(level, "Puzzle " + z.id + ": " + text, w); }
            else if (!F.PUZZLE_KINDS.includes(z.kind)) add("warning", "Puzzle " + z.id + " is of the kind '" + z.kind + "', which this editor's kit schema (js/kit-schema.js) does not list.", w);
            if (Object.keys(z.easier || {}).length && !p.game.access.easier_puzzles) add("note", "Puzzle " + z.id + " has easier settings, but the game does not offer the Easier puzzles option.", w);
            if (z.kind === "custom" && !z.draw_lua) add("warning", "Custom puzzle " + z.id + " draws nothing.", w);
            if (z.kind === "custom") for (const [k, code] of [["draw", z.draw_lua], ["tick", z.tick_lua]]) for (const pr of NeoLua.check(code || "")) add("error", "Puzzle " + z.id + " (" + k + "), line " + pr.line + ": " + pr.text, w);
        }
        for (const cv of p.conversations) {
            const w = { kind: "conversation", id: cv.id };
            if (cv.with && !chars.has(cv.with)) add("error", "Conversation " + cv.id + " is with an unknown character '" + cv.with + "'.", w);
            picture(cv.picture, w);
            const nodes = new Map(cv.nodes.map((n) => [n.id, n]));
            if (!nodes.has(cv.start)) add("error", "Conversation " + cv.id + " starts at '" + cv.start + "', which is not one of its parts.", w);
            const nseen = new Set();
            for (const n of cv.nodes) {
                const nw = Object.assign({ node: n.id }, w);
                if (nseen.has(n.id)) add("error", "Conversation " + cv.id + " has two parts named '" + n.id + "'.", nw);
                nseen.add(n.id);
                if (n.go && !nodes.has(n.go)) add("error", "Part " + n.id + " of " + cv.id + " goes to '" + n.go + "', which is not a part.", nw);
                if (n.replies.length === 0 && !n.go) add("note", "Part " + n.id + " of " + cv.id + " has no replies: the conversation ends there.", nw);
                if (n.replies.length > 0 && !n.replies.some((r) => r.done || r.go) && n.replies.every((r) => r.once)) add("warning", "Part " + n.id + " of " + cv.id + ": every reply is said once and none ends or leads on, so the player can be left with no reply.", nw);
                n.replies.forEach((r, i) => {
                    if (!r.text) add("error", "Reply " + (i + 1) + " of " + cv.id + "/" + n.id + " has no text.", nw);
                    if (r.go && !nodes.has(r.go)) add("error", "Reply " + (i + 1) + " of " + cv.id + "/" + n.id + " goes to '" + r.go + "', which is not a part.", nw);
                });
                for (const l of n.say.concat(...n.replies.map((r) => r.say))) {
                    if (l.who && l.who !== "player" && l.who !== "narrator" && !chars.has(l.who)) add("error", "A line in " + cv.id + "/" + n.id + " is said by an unknown character '" + l.who + "'.", nw);
                }
            }
            // Parts no path reaches from the start.
            const reached = new Set();
            const todo = [cv.start];
            while (todo.length) {
                const id = todo.pop();
                if (reached.has(id) || !nodes.has(id)) continue;
                reached.add(id);
                const n = nodes.get(id);
                if (n.go) todo.push(n.go);
                for (const r of n.replies) if (r.go) todo.push(r.go);
            }
            for (const n of cv.nodes) if (!reached.has(n.id)) add("warning", "Part " + n.id + " of " + cv.id + " is never reached from its start.", Object.assign({ node: n.id }, w));
        }
        for (const h of p.hints) if (!h.text) add("error", "A hint has no text.", { kind: "hints" });
        const seenJT = (xs, kind) => { for (const x of xs) if (!x.text) add("warning", "The " + kind + " " + x.id + " has no text.", { kind: kind === "task" ? "tasks" : "journal", id: x.id }); };
        seenJT(p.journal, "journal entry");
        seenJT(p.tasks, "task");

        // Steps and conditions: references, and flags read and set.
        const flagsSet = new Set(p.flags.filter((f) => f.initial).map((f) => f.name));
        const flagsRead = new Map(); // name -> first where
        const varsUsed = new Set();
        for (const z of p.puzzles) flagsSet.add("solved." + z.id);
        const ref = (set, id, what, where) => { if (id && !set.has(id)) add("error", "Unknown " + what + " '" + id + "' (" + F.whereText(where) + ").", where); };
        const need = (id, what, where) => { if (!id) add("error", "A step has no " + what + " (" + F.whereText(where) + ").", where); };
        const allLayerIds = new Set(Kit.DEFAULT_LAYERS.scene.concat(Kit.DEFAULT_LAYERS.puzzle).map((l) => l.id));
        for (const owner of p.scenes.concat(...p.scenes.map((x) => x.facings), p.puzzles)) for (const l of F.allLayers(owner.layers)) allLayerIds.add(l.id);
        F.walk(p, (steps, where) => {
            for (const s of steps) {
                switch (s.kind) {
                    case "go": case "zoom":
                        need(s.scene, "scene", where);
                        if (s.scene && !scenes.has(s.scene)) ref(new Set(), s.scene, "scene", where);
                        else if (s.facing && scenes.has(s.scene) && !scenes.get(s.scene).facings.some((f) => f.id === s.facing)) add("error", "Scene " + s.scene + " has no facing '" + s.facing + "' (" + F.whereText(where) + ").", where);
                        break;
                    case "give": case "take": need(s.item, "item", where); ref(items, s.item, "item", where); break;
                    case "talk": need(s.conversation, "conversation", where); ref(new Set(convs.keys()), s.conversation, "conversation", where); break;
                    case "puzzle": need(s.puzzle, "puzzle", where); ref(puzzles, s.puzzle, "puzzle", where); break;
                    case "flag": need(s.name, "flag", where); if (s.name) { flagsSet.add(s.name); if (!declaredFlags.has(s.name)) add("warning", "Flag '" + s.name + "' is set but not in the list of flags (" + F.whereText(where) + ").", where); } break;
                    case "var": need(s.name, "variable", where); if (s.name) { varsUsed.add(s.name); if (!declaredVars.has(s.name)) add("warning", "Variable '" + s.name + "' is not in the list of variables (" + F.whereText(where) + ").", where); } break;
                    case "journal": need(s.entry, "journal entry", where); ref(journal, s.entry, "journal entry", where); break;
                    case "task_add": case "task_done": need(s.task, "task", where); ref(tasks, s.task, "task", where); break;
                    case "sound": case "music": if (s.sound) sound(s.sound, where); else if (s.kind === "sound") need("", "sound", where); break;
                    case "timer": need(s.handler, "handler", where); if (s.handler && !handlers.has(s.handler) && !luaMentions(p, files).has(s.handler)) add("error", "Unknown handler '" + s.handler + "' (" + F.whereText(where) + ").", where); break;
                    case "say": if (s.who && s.who !== "player" && s.who !== "narrator" && !chars.has(s.who)) add("error", "Unknown character '" + s.who + "' (" + F.whereText(where) + ").", where); break;
                    case "layer": need(s.layer, "layer", where); if (s.layer && !allLayerIds.has(s.layer)) add("warning", "No scene or puzzle has the layer '" + s.layer + "' (" + F.whereText(where) + ").", where); break;
                    case "lua": for (const pr of NeoLua.check(s.code || "")) add("error", "Lua, line " + pr.line + ": " + pr.text + " (" + F.whereText(where) + ").", where); break;
                }
            }
        }, (c, where) => {
            for (const t of c.terms) {
                switch (t.kind) {
                    case "flag": if (t.name && !flagsRead.has(t.name)) flagsRead.set(t.name, where); if (t.name && !declaredFlags.has(t.name) && !/^solved\./.test(t.name)) add("warning", "Flag '" + t.name + "' is read but not in the list of flags (" + F.whereText(where) + ").", where); break;
                    case "var": if (t.name) varsUsed.add(t.name); if (t.name && !declaredVars.has(t.name)) add("warning", "Variable '" + t.name + "' is not in the list of variables (" + F.whereText(where) + ").", where); break;
                    case "item": ref(items, t.item, "item", where); break;
                    case "visited": ref(new Set(scenes.keys()), t.scene, "scene", where); break;
                    case "task": ref(tasks, t.task, "task", where); break;
                    case "journal": ref(journal, t.entry, "journal entry", where); break;
                    case "lua": for (const pr of NeoLua.check("return " + (t.code || "true"))) add("error", "Lua condition: " + pr.text + " (" + F.whereText(where) + ").", where); break;
                }
            }
        });
        for (const cv of p.conversations) for (const n of cv.nodes) for (const r of n.replies) for (const [k, v] of Object.entries(r.set || {})) if (v) flagsSet.add(k);
        // Flags a script sets (neo.flag.x = ..., neo.flag["x"] = ...) count as set.
        const luaText = allLua(p, files);
        for (const m of luaText.matchAll(/neo\.flag(?:\.([A-Za-z_][A-Za-z0-9_]*)|\[\s*["']([^"']+)["']\s*\])\s*=[^=]/g)) flagsSet.add(m[1] || m[2]);
        for (const [name, where] of flagsRead) if (!flagsSet.has(name)) add("warning", "Flag '" + name + "' is read but never set (" + F.whereText(where) + ").", where);
        for (const f of p.flags) if (f.name && !flagsRead.has(f.name) && !flagsSet.has(f.name) && !luaText.includes(f.name)) add("note", "Flag '" + f.name + "' is never used.", { kind: "flags", id: f.name });

        // Scripts.
        for (const s of p.scripts) {
            if (!has(s)) add("error", "The script " + s + " is missing.", { kind: "script", id: s });
            else for (const pr of NeoLua.check(text(files[s] || files[Object.keys(files).find((f) => f.toLowerCase() === s.toLowerCase())]))) add("error", s + ", line " + pr.line + ": " + pr.text, { kind: "script", id: s, line: pr.line });
        }
        for (const f of Object.keys(files)) {
            if (/\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f) && !p.scripts.includes(f)) add("warning", "The script " + f + " is not run: add it to the scripts list, or include it from one that is.", { kind: "script", id: f });
        }

        for (const x of F.extensions) if (x.validate) x.validate(p, files, add);

        // Reachability: scenes, conversations and puzzles nothing leads to.
        const reach = F.reachability(p, files);
        for (const s of p.scenes) if (!reach.scenes.has(s.id)) add("warning", "Scene " + s.id + " cannot be reached from the start scene.", { kind: "scene", id: s.id });
        for (const c of p.conversations) if (!reach.conversations.has(c.id)) add("warning", "Conversation " + c.id + " is never started.", { kind: "conversation", id: c.id });
        for (const z of p.puzzles) if (!reach.puzzles.has(z.id)) add("warning", "Puzzle " + z.id + " is never opened.", { kind: "puzzle", id: z.id });
        for (const it of p.items) if (!reach.items.has(it.id)) add("warning", "Item " + it.id + " is never given.", { kind: "item", id: it.id });
        if (!F.hasEnding(p, luaText)) add("note", "Nothing wins the game yet (a Win step, or neo.win in a script).", { kind: "game" });

        const order = { error: 0, warning: 1, note: 2 };
        out.sort((a, b) => order[a.level] - order[b.level]);
        return out;
    };

    function polyBox(poly) {
        let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
        for (let i = 0; i + 1 < poly.length; i += 2) { x0 = Math.min(x0, poly[i]); x1 = Math.max(x1, poly[i]); y0 = Math.min(y0, poly[i + 1]); y1 = Math.max(y1, poly[i + 1]); }
        return [x0, y0, x1 - x0, y1 - y0];
    }
    F.polyBox = polyBox;

    function text(bytes) {
        if (bytes == null) return "";
        if (typeof bytes === "string") return bytes;
        return new TextDecoder().decode(bytes);
    }
    F.text = text;

    // Every piece of Lua in the project: steps, conditions, custom puzzles and the maker's scripts.
    function allLua(p, files) {
        const parts = [];
        F.walk(p, (steps) => { for (const s of steps) if (s.kind === "lua") parts.push(s.code || ""); }, (c) => { for (const t of c.terms) if (t.kind === "lua") parts.push(t.code || ""); });
        for (const z of p.puzzles) parts.push(z.draw_lua || "", z.tick_lua || "");
        for (const f of Object.keys(files || {})) if (/\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)) parts.push(text(files[f]));
        return parts.join("\n");
    }
    function luaMentions(p, files) { return new Set(NeoLua.strings(allLua(p, files))); }

    F.hasEnding = (p, luaText) => {
        let found = /neo\.win\s*\(/.test(luaText || "");
        F.walk(p, (steps) => { if (steps.some((s) => s.kind === "win")) found = true; });
        return found;
    };

    // What can be reached from the start: scenes walked from the start scene through every step that leads on;
    // conversations, puzzles and items reached on the way. A name a script mentions in a string counts as reached
    // (a script may lead anywhere).
    F.reachability = function (p, files) {
        const mentioned = luaMentions(p, files);
        const scenes = new Map(p.scenes.map((s) => [s.id, s]));
        const convs = new Map(p.conversations.map((c) => [c.id, c]));
        const puzzles = new Map(p.puzzles.map((z) => [z.id, z]));
        const R = { scenes: new Set(), conversations: new Set(), puzzles: new Set(), items: new Set() };
        const todo = [];
        const visit = (kind, id) => { if (id && !R[kind].has(id)) { R[kind].add(id); todo.push([kind, id]); } };
        const follow = (steps) => {
            for (const s of steps || []) {
                if (s.kind === "if") follow(s.then);
                if ((s.kind === "go" || s.kind === "zoom") && scenes.has(s.scene)) visit("scenes", s.scene);
                else if (s.kind === "talk" && convs.has(s.conversation)) visit("conversations", s.conversation);
                else if (s.kind === "puzzle" && puzzles.has(s.puzzle)) visit("puzzles", s.puzzle);
                else if (s.kind === "give" && s.item) visit("items", s.item);
            }
        };
        if (scenes.has(p.game.start.scene)) visit("scenes", p.game.start.scene);
        for (const id of mentioned) {
            if (scenes.has(id)) visit("scenes", id);
            if (convs.has(id)) visit("conversations", id);
            if (puzzles.has(id)) visit("puzzles", id);
            if (p.items.some((i) => i.id === id)) visit("items", id);
        }
        for (const h of p.handlers) follow(h.steps);
        follow(p.game.on_start);
        for (const it of p.items) for (const c of it.combine) follow(c.steps);
        for (const x of F.extensions) if (x.reach) x.reach(p, follow, visit);
        while (todo.length) {
            const [kind, id] = todo.pop();
            if (kind === "scenes") {
                const s = scenes.get(id);
                follow(s.on_enter); follow(s.on_leave);
                if (s.back && scenes.has(s.back)) visit("scenes", s.back);
                for (const pl of s.places.concat(...s.facings.map((f) => f.places))) {
                    follow(pl.click);
                    for (const u of pl.uses) follow(u.steps);
                }
            } else if (kind === "conversations") {
                const c = convs.get(id);
                follow(c.on_end);
                for (const n of c.nodes) { follow(n.steps); for (const r of n.replies) follow(r.steps); }
            } else if (kind === "puzzles") {
                const z = puzzles.get(id);
                follow(z.on_solve); follow(z.on_leave); follow(z.on_wrong);
                for (const sp of z.spots) follow(sp.steps);
            }
        }
        return R;
    };

    // A project's id for a new thing: the base, or base2, base3...
    F.freshId = function (taken, base) {
        const set = new Set(taken);
        if (!set.has(base)) return base;
        for (let i = 2; ; i++) if (!set.has(base + i)) return base + i;
    };

    root.NeoFormat = F;
    if (typeof module !== "undefined" && module.exports) {
        module.exports = F;
        // (Outside a browser, the feature modules join as the page's script tags join them there.)
        require("./knowledge.js");
        require("./lines.js");
        require("./cutscenes.js");
        require("./schedules.js");
        require("./space.js");
    }
})(typeof self !== "undefined" ? self : globalThis);
