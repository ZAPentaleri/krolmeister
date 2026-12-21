// Part of the Krolmeister Project (2019-2026).
// A quick check of the editor's format code under Node (18 or later): reads a project folder, checks it,
// compiles it, writes the package, reads the package back, and checks that a broken copy is caught.
//     node tests/check.js [PROJECT_FOLDER] [OUT_FOLDER]
// With OUT_FOLDER, the package, the generated game folder and a trial package of the safe puzzle are written there
// (for krolneo).
"use strict";
const fs = require("fs");
const path = require("path");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
const KP = globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");
const Z = require("../js/zip.js");
globalThis.NeoTheme = require("../js/theme.js");
require("../js/look.js");

const folder = path.resolve(process.argv[2] || path.join(__dirname, "..", "samples", "three-rooms"));
const outDir = process.argv[3] ? path.resolve(process.argv[3]) : null;
let failed = 0;
function ok(cond, what) { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; }

function readTree(dir, base) {
    const out = {};
    for (const name of fs.readdirSync(dir)) {
        const full = path.join(dir, name);
        const rel = base ? base + "/" + name : name;
        if (fs.statSync(full).isDirectory()) Object.assign(out, readTree(full, rel));
        else out[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return out;
}

(async () => {
    const files = readTree(folder, "");
    const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
    const problems = F.validate(project, files);
    for (const p of problems) console.log("     " + p.level + ": " + p.text);
    ok(!problems.some((p) => p.level === "error"), "the sample project has no errors");

    const lua = F.compileLua(project);
    ok(NeoLua.check(lua).length === 0, "the generated script is well formed");
    const members = F.packageMembers(project, files);
    ok(members[0][0] === "manifest.json", "the manifest comes first");
    ok(!members.some(([n]) => n === F.PROJECT_FILE), "the editor's own file is left out of the package");
    const zip = Z.write(members);
    const back = await Z.read(zip);
    ok(back.length === members.length && back.every(([n, d], i) => n === members[i][0] && Buffer.compare(Buffer.from(d), Buffer.from(members[i][1])) === 0), "the package reads back the same");
    ok(Buffer.compare(Buffer.from(Z.write(members)), Buffer.from(zip)) === 0, "the same project makes the same bytes");
    ok(Z.crc32(new TextEncoder().encode("123456789")) === 0xCBF43926, "CRC-32 of the standard test string");

    // Difficulty levels and accessibility options, from the game's settings to the manifest.
    const leveled = F.normalize(JSON.parse(JSON.stringify(project)));
    Object.assign(leveled.game, { levels: "easy | Easy | More time\nhard | Hard", level_default: "hard", level_menu: "change", access_own: "big_text | Large text | on" });
    leveled.game.access.no_timers = leveled.game.access.countdown_number = true;
    const lm = F.compileManifest(leveled);
    ok(JSON.stringify(lm.difficulty) === JSON.stringify({ levels: [{ id: "easy", name: "Easy", about: "More time" }, { id: "hard", name: "Hard" }], default: "hard", menu: "change" }), "difficulty levels reach the manifest");
    ok(JSON.stringify(lm.accessibility) === JSON.stringify(["no_timers", "countdown_number", { id: "big_text", name: "Large text", default: true }]), "accessibility options reach the manifest");
    ok(!F.compileManifest(project).difficulty && !F.compileManifest(project).accessibility, "no levels or options unless declared");

    // A puzzle's settings by level and for easier puzzles, from the puzzle page's cells to the script.
    const tz = F.newPuzzle("dial", "code");
    Object.assign(tz, { answer: "1234" });
    tz.levels.easy = { given: F.tuneValue("2"), hint_at_once: F.tuneValue("yes") };
    tz.levels.hard = {};
    tz.easier = { tolerance: F.tuneValue("1"), skip_after: F.tuneValue("3") };
    leveled.puzzles.push(tz);
    leveled.game.access.easier_puzzles = true;
    const tl = F.compileLua(leveled);
    ok(NeoLua.check(tl).length === 0, "a script with puzzle levels is well formed");
    ok(/levels = \{\s*easy = \{ given = 2, hint_at_once = true \},\s*\}/.test(tl) && !/hard = /.test(tl), "puzzle settings by level reach the script, empty levels left out");
    ok(/easier = \{ tolerance = 1, skip_after = 3 \}/.test(tl), "easier settings reach the script");
    ok(F.tuneValue("") === undefined && F.tuneValue("no") === false && F.tuneValue("slow") === "slow", "cells read as none, yes/no, numbers or words");
    const tuneOff = F.normalize(JSON.parse(JSON.stringify(leveled)));
    tuneOff.game.access.easier_puzzles = false;
    tuneOff.puzzles[tuneOff.puzzles.length - 1].levels.medium = { given: 1 };
    const tuneFound = F.validate(tuneOff, files).map((p) => p.level + ": " + p.text);
    ok(tuneFound.some((t) => /^warning: Puzzle dial has settings for the level 'medium'/.test(t)), "caught: settings for an undeclared level");
    ok(tuneFound.some((t) => /^note: Puzzle dial has easier settings, but the game does not offer/.test(t)), "noted: easier settings without the option");

    // A broken copy: a missing scene, an unknown item, an unclosed block, an unreachable scene, an unknown flag.
    const bad = JSON.parse(JSON.stringify(project));
    bad.scenes[0].facings[0].places[2].click = [{ kind: "zoom", scene: "nowhere" }];
    bad.scenes[0].facings[0].places[3].uses = [{ item: "ghost", steps: [] }];
    bad.scenes.push(F.newScene("attic"));
    bad.handlers[0].steps.push({ kind: "lua", code: "if neo.flag.x then\n  neo.say('hi')" });
    bad.conversations[0].nodes[0].replies[0].when.terms.push({ kind: "flag", name: "never_set", is: true });
    const found = F.validate(F.normalize(bad), files).map((p) => p.level + ": " + p.text);
    const expect = (re, what) => ok(found.some((t) => re.test(t)), "caught: " + what);
    expect(/^error: Unknown scene 'nowhere'/, "a missing scene");
    expect(/^error: Click place pell takes an unknown item 'ghost'/, "an unknown item");
    expect(/^error: Lua, line 1: 'if' is not closed/, "an unclosed block");
    expect(/^warning: Scene attic cannot be reached/, "an unreachable scene");
    expect(/^warning: Scene drawer cannot be reached/, "a scene cut off by the broken link");
    expect(/^warning: Flag 'never_set' is read but never set/, "a flag read but never set");

    // A trial package: one puzzle alone, at a level, with Easier on.
    const trialProject = F.normalize(JSON.parse(JSON.stringify(leveled)));
    const trial = { puzzle: "safe", level: "easy", easier: true };
    const tm = F.trialMembers(trialProject, files, trial);
    const tman = JSON.parse(F.text(tm[0][1]));
    const tlua = F.text(tm[1][1]);
    ok(tm[0][0] === "manifest.json" && tm[1][0] === F.MAIN_SCRIPT && tm.length === members.length, "the trial package holds the manifest, its script and the same files");
    ok(NeoLua.check(tlua).length === 0, "the trial script is well formed");
    ok(tman.id === "three-rooms-try" && tman.start === F.trialScene(trialProject) && tman.checkpoint_at_start === false, "the trial is a game of its own that starts in its own scene");
    ok(JSON.stringify(tman.difficulty) === JSON.stringify({ levels: [{ id: "easy", name: "Easy", about: "More time" }], default: "easy", menu: false }), "the trial plays at the level asked for, with no choice");
    ok(/neo\.on_start\(function\(\)\n    neo\.option\("easier_puzzles", true\)\n    TRY\.open\(\)\nend\)\n$/.test(tlua), "the trial sets Easier and opens the puzzle at once");
    ok(/PUZZLES\["safe"\]\(\)/.test(tlua.slice(tlua.indexOf("function TRY.open()"))), "the trial opens the puzzle asked for");
    const safeDef = tlua.slice(tlua.indexOf('PUZZLES["safe"] = function()'), tlua.indexOf("\nend\n", tlua.indexOf('PUZZLES["safe"] = function()')));
    ok(/on_solve = function\(p\) TRY\.solved\(p\) end/.test(safeDef) && !/neo\.win|tasks\.done/.test(safeDef), "the puzzle's own steps give way to the trial's");
    ok(!/neo\.tasks\.add\("study"/.test(tlua) && /neo\.on_start = function\(\) end\nneo\.include\("scripts\/game\.lua"\)\nneo\.on_start = game_on_start/.test(tlua), "the game's start steps and its scripts' starts are left out");
    const trialZip = Z.write(tm);
    ok((await Z.read(trialZip)).length === tm.length, "the trial package reads back");
    ok(F.compileLua(project) === lua && !/TRY/.test(lua), "the game's own script has no trial in it");

    // Progression: the chart's boxes and arrows from the sample's steps and conditions.
    const G = require("../js/progress.js");
    const g = G.layout(G.graph(project, files));
    const gb = new Map(g.boxes.map((b) => [b.id, b]));
    const has = (from, to, kind, fact) => g.edges.some((e) => e.from === from && e.to === to && e.kind === kind && (fact == null || e.fact === fact));
    const useKey = "use:hall/north/study_door_locked/key", door = "place:hall/north/study_door";
    ok(gb.has(door) && gb.has(useKey) && gb.has("reply:pell/hello/1") && gb.has("place:hall/south/front_door_carving"), "the gated places, the key's use and the reply that sets a flag are boxes");
    ok(has(useKey, door, "unlocks", "study_open"), "the study door unlocks from the key's use (study_open)");
    ok(has("item:key", useKey, "unlocks", "key") && has("scene:drawer", "item:key", "leads"), "the key is given in the drawer, and unlocks its use");
    ok(has("scene:study", "reply:pell/hello/1", "unlocks", "saw_safe") && has("reply:pell/hello/1", "place:hall/south/front_door_carving", "unlocks", "heard_code_hint"), "the safe tried unlocks the reply, which unlocks the carving");
    ok(has("puzzle:safe", "win", "leads"), "solving the safe wins");
    ok(g.boxes.every((b) => b.reached) && g.problems.length === 0, "every box is reached and nothing is marked (" + g.problems.map((x) => x.text).join("; ") + ")");
    ok(gb.get("start").layer === 0 && gb.get("win").layer > Math.max(...g.boxes.filter((b) => b.id !== "win").map((b) => b.layer)), "laid out from the start to the win");
    ok(gb.get("scene:hall").layer < gb.get(door).layer && gb.get(useKey).layer < gb.get(door).layer && gb.get(door).layer < gb.get("scene:study").layer, "layers follow the unlocking");
    ok(g.boxes.some((b) => b.kind === "lua" && b.reached), "a Lua condition is a box, taken to hold");
    // A broken copy: an attic nothing leads to, a flag set but never read, one read but never set, and two places
    // that only unlock each other.
    const gbad = F.normalize(JSON.parse(JSON.stringify(project)));
    const attic = F.newScene("attic");
    gbad.scenes.push(attic);
    const study = gbad.scenes.find((s) => s.id === "study");
    study.places.find((pl) => pl.id === "lamp").click = [{ kind: "flag", name: "lamp_on", value: true }];
    study.places.push(Object.assign(F.newPlace("hatch"), { when: { any: false, terms: [{ kind: "flag", name: "hatch_known", is: true }] }, click: [{ kind: "go", scene: "attic" }] }));
    study.places.push(Object.assign(F.newPlace("left"), { when: { any: false, terms: [{ kind: "flag", name: "b", is: true }] }, click: [{ kind: "flag", name: "a", value: true }] }));
    study.places.push(Object.assign(F.newPlace("right"), { when: { any: false, terms: [{ kind: "flag", name: "a", is: true }] }, click: [{ kind: "flag", name: "b", value: true }] }));
    const bg = G.graph(gbad, files);
    const marks = (id) => (bg.boxes.find((b) => b.id === id) || { marks: [] }).marks.join("; ");
    ok(/never reached/.test(marks("scene:attic")), "marked: a scene nothing reaches");
    ok(/sets the flag lamp_on, which nothing reads/.test(marks("scene:study")), "marked: a flag set but never read");
    ok(/reads the flag hatch_known, which nothing sets/.test(marks("place:study//hatch")), "marked: a flag read but never set");
    ok(/in a cycle/.test(marks("place:study//left")) && /in a cycle/.test(marks("place:study//right")), "marked: two places that only unlock each other");
    ok(!/never reached/.test(marks("scene:study")), "what the sample reaches stays reached");

    // The kit's default layout (tests/kit-layout.js compares it with the engine through krolneo).
    const K = require("../js/kit.js");
    const box = (parts, id) => { const x = parts.find((q) => q.id === id); return x ? [x.x, x.y, x.w, x.h].join(",") : "none"; };
    const dials = K.layout(Object.assign(F.newPuzzle("d", "code"), { answer: "1234", title: "T" }), 1280, 720);
    ok(box(dials, "up:1") === "491,300,64,34" && box(dials, "dial:4") === "725,340,64,80" && box(dials, "try") === "580,478,120,34" && box(dials, "title") === "0,12,1280,30", "the dials, Try and the title where the kit puts them");
    ok(box(dials, "leave") === "1174,678,96,32" && box(dials, "skip") === "10,678,96,32", "Leave and Skip where the kit puts them");
    const pad = K.layout(Object.assign(F.newPuzzle("k", "code"), { answer: "12", input: "keys" }), 1280, 720);
    ok(["display", "key:1", "key:10", "clear", "enter"].every((id) => pad.some((q) => q.id === id)) && !pad.some((q) => q.id === "try"), "a keypad has a display, a key a symbol (key:1 to key:10), Clear and Enter, and no Try");
    ok(box(pad, "display") === "532,168,216,56" && box(pad, "key:1") === "532,240,64,64" && box(pad, "key:10") === "532,468,64,64" && box(pad, "clear") === "532,548,102,44" && box(pad, "enter") === "646,548,102,44", "the keypad where the kit puts it");
    const pad2 = K.layout(Object.assign(F.newPuzzle("k", "code"), { answer: "12", input: "keys", enter: false, display: false, columns: 4, keys: [{ id: "a" }, { id: "b" }, { id: "*", label: "star" }] }), 1280, 720);
    ok(pad2.filter((q) => q.id.startsWith("key:")).map((q) => q.id).join(" ") === "key:1 key:2 key:3" && !pad2.some((q) => q.id === "enter" || q.id === "display") && box(pad2, "clear") === "494,398,292,44", "a keypad's own keys, four a row, without Enter or a display");
    const faced = K.layout(Object.assign(F.newPuzzle("d", "code"), { answer: "12", turn: "face", dial_check: "auto" }), 1280, 720);
    ok(!faced.some((q) => /^(up|down):|^try$/.test(q.id)) && faced.find((q) => q.id === "dial:1").target === "dial:1", "dials turned by a click on the face, checked at once: no arrows and no Try");
    const tried = K.layout(Object.assign(F.newPuzzle("o", "order"), { pieces: [{ id: "a" }, { id: "b" }], order_check: "try" }), 1280, 720);
    ok(box(tried, "try") === "580,445,120,34" && tried.some((q) => q.id === "piece:a" && q.look), "an order puzzle's Try, and each piece's look");
    const eff = K.effective(dials.find((q) => q.id === "up:1"), { x: 10, picture: "up.png", looks: { pressed: { picture: "down.png", offset: [0, 2] } } }, "pressed");
    ok(eff.x === 10 && eff.y === 300 && eff.picture === "down.png" && eff.offset[1] === 2, "a part as drawn: moved by the layout, with the look of its state");

    // Warped pictures.
    const near = (a, b) => Math.abs(a - b) < 1e-6;
    const m = K.warpMatrix([0, 0, 100, 50], { rotate: 90 });
    const p0 = K.apply(m, 0, 0);
    ok(near(p0[0], 75) && near(p0[1], -25), "a turn of 90 degrees about the middle");
    const sq = K.apply(K.warpMatrix([0, 0, 100, 100], { sx: 0.5, flip: "y" }), 100, 100);
    ok(near(sq[0], 75) && near(sq[1], 0), "squashed across and flipped upside down");
    const q = [10, 20, 200, 0, 220, 150, 0, 120];
    const Hm = K.homography(q);
    ok([[0, 0], [1, 0], [1, 1], [0, 1]].every(([u, v], i) => { const r = K.mapH(Hm, u, v); return near(r[0], q[i * 2]) && near(r[1], q[i * 2 + 1]); }), "four free corners: the perspective map meets each corner");
    const mw = K.moveWarp({ quad: q.slice(), origin: [5, 5] }, 10, -5);
    ok(mw.quad[0] === 20 && mw.quad[1] === 15 && mw.origin[0] === 5, "free corners move with the part; the origin is the box's own");
    const turned = K.apply(K.warpMatrix([100, 100, 100, 50], { rotate: 180, origin: [0, 0] }), 150, 100);
    ok(near(turned[0], 50) && near(turned[1], 100), "the origin counts from the box's top left");
    ok(K.frameRect({ frame_w: 32, frame_h: 16 }, 5, 128, 64).join(",") === "0,16,32,16", "a sprite frame counts left to right, then down, from 1");

    // A puzzle changed every way the editor allows, compiled.
    const kz = F.normalize(JSON.parse(JSON.stringify(project)));
    kz.game.sprites.push(Object.assign(K.newSprite("stones"), { picture: "pictures/stones.png", frame_w: 64, frame_h: 64, frames: 4 }));
    const kp = Object.assign(F.newPuzzle("pad", "code"), { answer: "42", input: "keys", clear: true, mask: true, press: "latch", on_solve_parts: "lock", on_wrong_parts: "release", reset_after_ms: 800 });
    kp.keys = [{ id: "4", label: "4" }, { id: "2", label: "2" }, { id: "star", label: "*" }];
    kp.sounds = { press: "sounds/click.ogg" };
    kp.layout = { "key:1": { x: 100, y: 120, w: 80, h: 60, picture: "stones", frame: 2, warp: { rotate: 15, skew: [10, 0] }, press: "sticky", no_marks: true, looks: { pressed: { picture: "stones", frame: 3, offset: [0, 2] } } },
        clear: { hidden: true }, enter: { x: 900, y: 600, layer: "vines" } };
    kp.decor = [Object.assign(F.newDecor("plaque"), { picture: "stones", frame: 1, warp: { quad: [0, 0, 100, 10, 90, 80, 5, 70] }, when: { any: false, terms: [{ kind: "flag", name: "lamp_lit", is: true }] } })];
    kp.spots = [Object.assign(F.newSpot("crack"), { steps: [{ kind: "say", text: "A crack." }] })];
    kp.layers = [Object.assign(K.newLayer("backdrop"), {}), Object.assign(K.newLayer("parts"), {}), Object.assign(K.newLayer("shade"), { group: true, opacity: 0.5, blend: "multiply",
        layers: [Object.assign(K.newLayer("vines"), { offset: [4, 0], when: { any: false, terms: [{ kind: "flag", name: "lamp_lit", is: false }] } })] })];
    kz.puzzles.push(kp);
    kz.flags.push({ name: "lamp_lit", initial: false, note: "" });
    const kl = F.compileLua(kz);
    const padDef = kl.slice(kl.indexOf('PUZZLES["pad"]'), kl.indexOf("\nend\n", kl.indexOf('PUZZLES["pad"]')));
    ok(NeoLua.check(kl).length === 0, "a puzzle with layout, states, decor, spots, layers and options compiles well formed");
    ok(/input = "keys"/.test(padDef) && /keys = \{ \{ symbol = "4" \}, \{ symbol = "2" \}, \{ symbol = "star", label = "\*" \} \}/.test(padDef) && /mask = true/.test(padDef) && !/clear = (true|false)/.test(padDef) && !/enter = (true|false)/.test(padDef), "the keypad's keys (one more than the digits) and options reach the script, defaults left out");
    ok(/press = "latch"/.test(padDef) && /on_solve_parts = "lock"/.test(padDef) && /on_wrong_parts = "release"/.test(padDef) && /reset_after_ms = 800/.test(padDef) && /sounds = \{ press = "sounds\/click\.ogg" \}/.test(padDef), "press behavior, outcomes, the reset and sounds reach the script");
    ok(/\["key:1"\] = \{\s*x = 100,\s*y = 120,\s*w = 80,\s*h = 60,\s*picture = "stones",\s*frame = 2,\s*warp = \{ rotate = 15, skew = \{ 10, 0 \} \},\s*press = "sticky",\s*marks = false,\s*looks = \{\s*pressed = \{ picture = "stones", frame = 3, offset = \{ 0, 2 \} \},/.test(padDef), "a part's place, picture, frame, warp, press, marks and pressed look reach the layout");
    ok(/clear = \{ hidden = true \}/.test(padDef) && /enter = \{ x = 900, y = 600, layer = "vines" \}/.test(padDef), "a hidden part, and a part moved to another layer");
    ok(/decor = \{\s*\{ id = "plaque", x = 40, y = 40, w = 120, h = 80, picture = "stones", frame = 1, shape = "panel", warp = \{ quad = \{ 0, 0, 100, 10, 90, 80, 5, 70 \} \}, when = function\(p\) return \(neo\.flag\["lamp_lit"\]\) end \}/.test(padDef), "decor with a sprite frame, free corners and a condition");
    ok(/spots = \{\s*\{\s*id = "crack",[\s\S]*act = function\(p\)\s*neo\.say\("A crack\."\)/.test(padDef), "a spot with its steps");
    ok(/layers = \{\s*\{ id = "backdrop" \},\s*\{ id = "parts" \},\s*\{\s*id = "shade",\s*opacity = 0\.5,\s*blend = "multiply",\s*layers = \{\s*\{ id = "vines", when = function\(\) return \(not neo\.flag\["lamp_lit"\]\) end, offset = \{ 4, 0 \} \},/.test(padDef), "layers: a group (a layer holding layers) with its opacity and blend, holding a layer with a condition and an offset");
    const km = F.compileManifest(kz);
    ok(JSON.stringify(km.sprites) === JSON.stringify({ stones: { picture: "pictures/stones.png", frame_w: 64, frame_h: 64, frames: 4, ms: 100 } }), "sprite sheets reach the manifest");
    const fresh = F.normalize({ puzzles: [{ id: "plain", kind: "sequence", buttons: [{ id: "a" }], sequence: ["a"] }] });
    const freshLua = F.compileLua(fresh);
    ok(!/layout =|decor =|spots =|layers =|press =|show =|on_wrong_press|sounds =|check =|wrap =|turn =/.test(freshLua + F.compileLua(F.normalize({ puzzles: ["code", "order", "match"].map((kind) => ({ id: "p" + kind, kind })) }))), "a puzzle left as the kit has it writes none of the new settings");
    // Scenes: layers, a place on a layer with a sprite frame and a warp, and the step that changes a layer.
    const sl = F.normalize(JSON.parse(JSON.stringify(project)));
    const hall = sl.scenes.find((s) => s.facings.length);
    hall.facings[0].layers = [K.newLayer("backdrop"), K.newLayer("places"), Object.assign(K.newLayer("night"), { color: "night", opacity: 0.6, blend: "multiply", when: { any: false, terms: [{ kind: "flag", name: "dark", is: true }] } })];
    Object.assign(hall.facings[0].places[0], { layer: "night", picture: "stones", frame: 4, warp: { sx: 1.5 } });
    sl.game.sprites.push(Object.assign(K.newSprite("stones"), { picture: "pictures/stones.png" }));
    sl.handlers[0].steps.push({ kind: "layer", layer: "night", visible: "hide", opacity: 0.2, ms: 500, move: true, offset: [10, 0] });
    const sll = F.compileLua(sl);
    const placeId = hall.facings[0].places[0].id;
    ok(NeoLua.check(sll).length === 0 && /layers = \{\s*\{ id = "backdrop" \},\s*\{ id = "places" \},\s*\{\s*id = "night",\s*when = function\(\) return \(neo\.flag\["dark"\]\) end,\s*opacity = 0\.6,\s*blend = "multiply",\s*color = "night",\s*places = \{\s*\{\s*id = "/.test(sll), "a facing's layers, one a night over the scene with a condition, holding a place");
    const nightAt = sll.indexOf('id = "night"'), placeAt = sll.indexOf('id = "' + placeId + '"');
    ok(placeAt > nightAt && /frame = 4,\s*warp = \{ sx = 1\.5 \},/.test(sll) && !/layer = "night"/.test(sll), "a place on a layer is listed in the layer, with its sprite frame and warp");
    ok(/neo\.layer\("night"\):hide\(\)\n\s*neo\.layer\("night"\):fade\(0\.2, 500\)\n\s*neo\.layer\("night"\):move\(10, 0, 500\)/.test(sll), "the step that changes a layer at run time");
    // Play and Try: graybox and sketch only.
    const pv = JSON.parse(F.text(F.packageMembers(project, files, { graybox: true, sketch_only: true })[0][1]));
    ok(pv.graybox === true && pv.sketch_only === true && !F.compileManifest(project).sketch_only, "Play passes graybox and sketch only to the player's package");
    const tv = F.compileManifest(project, { puzzle: "safe", level: "", easier: false, graybox: true, sketch_only: true });
    ok(tv.graybox === true && tv.sketch_only === true, "Try passes graybox and sketch only to the trial");
    // The checks on all of it.
    const kbad = F.normalize(JSON.parse(JSON.stringify(kz)));
    const kbp = kbad.puzzles.find((z) => z.id === "pad");
    kbp.layout["key:9"] = { x: 1 };
    kbp.layout["key:1"].layer = "nowhere";
    kbp.answer = "47";
    kbp.spots.push(F.newSpot("crack"));
    kbp.layers.push(K.newLayer("parts"));
    kbad.game.sprites[0].picture = "";
    kbad.handlers[0].steps.push({ kind: "layer", layer: "fog", visible: "show", opacity: "", ms: 0, offset: [0, 0] });
    const kf = F.validate(kbad, files).map((x) => x.level + ": " + x.text);
    const kexpect = (re, what) => ok(kf.some((t) => re.test(t)), "caught: " + what);
    kexpect(/^warning: Puzzle pad lays out the part 'key:9', which it does not have/, "a layout for a part the puzzle does not have");
    kexpect(/^error: Puzzle pad, part key:1 is on the layer 'nowhere'/, "a part on a layer that does not exist");
    kexpect(/^error: Puzzle pad: the answer uses symbols the keypad does not have/, "an answer the keypad cannot type");
    kexpect(/^error: Puzzle pad: the spot id 'crack' is taken/, "two spots with one id");
    kexpect(/^warning: Puzzle pad: the spot crack does nothing/, "a spot that does nothing");
    kexpect(/^error: Puzzle pad has two layers named 'parts'/, "two layers with one id");
    kexpect(/^error: The sprite sheet stones has no picture/, "a sprite sheet with no picture");
    kexpect(/^warning: No scene or puzzle has the layer 'fog'/, "a step that changes a layer nothing has");
    ok(!F.validate(kz, Object.assign({ "pictures/stones.png": files[Object.keys(files).find((f) => /\.png$/.test(f))], "sounds/click.ogg": new Uint8Array(4) }, files)).some((x) => x.level === "error" && /pad|stones|layer/.test(x.text)), "the changed puzzle itself has no errors");

    // Settings by level: cells typed by their row, 0 as none, words kept as words.
    ok(F.tuneValue("2 tries", "number") === null && F.tuneValue("1,5", "number") === null && F.tuneValue("3", "number") === 3, "a number cell takes only a number");
    ok(F.tuneValue("1", "yesno") === true && F.tuneValue("0", "yesno") === false && F.tuneValue("maybe", "yesno") === null, "a yes/no cell takes yes/no or 1/0 only");
    ok(F.tuneValue("0042", "any") === "0042" && F.tuneValue("42", "any") === 42 && F.tuneValue("01234", "any") === "01234", "an own setting keeps its leading zeros");
    const tz2 = F.normalize(JSON.parse(JSON.stringify(leveled)));
    const seqz = Object.assign(F.newPuzzle("seq", "sequence"), { buttons: [{ id: "a" }], sequence: ["a"], time_ms: 5000, tune_own: ["answer"] });
    seqz.levels.easy = { time_ms: 0, skip_after: 0, answer: "0042" };
    seqz.levels.hard = { skip_after: "2 tries", shuffle: true, length: 0 };
    seqz.easier = { hint_at_once: 1 };
    tz2.puzzles.push(seqz);
    const sql = F.compileLua(tz2);
    ok(/easy = \{ time_ms = false, skip_after = false, answer = "0042" \}/.test(sql), "0 for the time and for Skip is written as none; words stay words");
    const sqf = F.validate(tz2, files).map((x) => x.level + ": " + x.text);
    ok(sqf.some((t) => /^error: Puzzle seq: 'Skip after wrong tries' \(level hard\) must be a number, not '2 tries'/.test(t)), "caught: words in a number setting");
    ok(sqf.some((t) => /^error: Puzzle seq: 'First hint at once' \(Easier\) must be yes or no/.test(t)), "caught: a number in a yes/no setting");
    ok(sqf.some((t) => /^error: Puzzle seq: 'Steps used' \(level hard\) cannot be 0/.test(t)), "caught: no steps used");
    ok(sqf.some((t) => /^warning: Puzzle seq has the setting 'shuffle' \(level hard\), which is not a setting of a sequence puzzle/.test(t)), "caught: a setting left from another kind");
    // Puzzle hints, for the first hint at once.
    const hz = F.normalize(JSON.parse(JSON.stringify(leveled)));
    const hp = Object.assign(F.newPuzzle("hinted", "code"), { answer: "12" });
    hp.levels.easy = { hint_at_once: true };
    hz.puzzles.push(hp);
    ok(F.validate(hz, files).some((x) => /^Puzzle hinted gives its first hint at once, but has no hints/.test(x.text)), "caught: a first hint at once with no hints");
    hp.hints = ["Count the clocks.", "Two clocks."];
    ok(/hints = \{ "Count the clocks\.", "Two clocks\." \}/.test(F.compileLua(hz)), "a puzzle's hints reach the script");
    // Progression.
    const pr = F.normalize(JSON.parse(JSON.stringify(project)));
    const cz = Object.assign(F.newPuzzle("vaultlock", "custom"), { draw_lua: "if p.state.done then neo.flag.vault_open = true neo.tasks.done(\"find\") end" });
    pr.puzzles.push(cz);
    pr.tasks.push({ id: "find", text: "Find it." });
    const prs = pr.scenes.find((s) => s.id === "study");
    prs.places.push(Object.assign(F.newPlace("vaultlock_open", [0, 0, 10, 10]), { click: [{ kind: "puzzle", puzzle: "vaultlock" }] }));
    prs.places.push(Object.assign(F.newPlace("vault_door"), { when: { any: false, terms: [{ kind: "flag", name: "vault_open", is: true }] }, look: "Open." }));
    prs.places.push(Object.assign(F.newPlace("found_note"), { when: { any: false, terms: [{ kind: "task", task: "find", is: true }] }, look: "Found." }));
    pr.scenes.push(Object.assign(F.newScene("east"), { places: [Object.assign(F.newPlace("to_west"), { click: [{ kind: "go", scene: "west" }] })] }));
    pr.scenes.push(Object.assign(F.newScene("west"), { places: [Object.assign(F.newPlace("to_east"), { click: [{ kind: "go", scene: "east" }] })] }));
    const pg = G.graph(pr, files);
    const pmarks = (id) => (pg.boxes.find((b) => b.id === id) || { marks: ["missing"] }).marks.join("; ");
    ok(!/nothing sets|never reached/.test(pmarks("place:study//vault_door")), "a flag a custom puzzle's Lua sets counts as set (" + pmarks("place:study//vault_door") + ")");
    ok(!/never reached/.test(pmarks("place:study//found_note")), "a task done in Lua counts as done (" + pmarks("place:study//found_note") + ")");
    ok(/never reached/.test(pmarks("scene:east")) && !/in a cycle/.test(pmarks("scene:east")), "two unreached scenes that only lead to each other are not called an unlock cycle");

    {
    // The kit's presets: the schema kept in js/kit-schema.js, and the panel's model over a schema of every type.
    const shipped = KP.presetNames();
    ok(shipped.every((n) => KP.options(n).every((o) => o.default === undefined || ((KP.show(o, o.default) === "" ? KP.read(o, "") === undefined : KP.same(KP.read(o, KP.show(o, o.default)), o.default)) && !KP.problem(o, o.default)))),
        "the kept kit schema's defaults read back as themselves (" + shipped.length + " presets)");
    const saved = KP.schema;
    KP.load({ presets: { "dial set": { schema: [
        { id: "n", type: "int", default: 2, min: 1, by_level: true, group: "Board" }, { id: "on", type: "bool", default: true },
        { id: "how", type: "choice", default: "up", choices: ["up", "down"], by_level: true }, { id: "where", type: "part" },
        { id: "look", type: "picture" }, { id: "cells", type: "grid" }, { id: "odd", type: "shape" }] }, empty: { schema: {} } },
        option_types: ["int", "bool", "choice", "part", "picture", "grid"], events: [] });
    ok(F.puzzleKinds().join(",") === F.PUZZLE_KINDS.concat(["dial set", "empty", "make"]).join(",") && F.isPresetKind("empty") && !F.isPresetKind("code"), "presets join the puzzle kinds after the stock ones");
    const pz = Object.assign(F.newPuzzle("dials", "dial set"), { kit: { n: 4, on: true, how: "down", cells: ["ab", "cd"], odd: { r: 2 }, look: "pictures/gone.png" } });
    pz.levels = { hard: { n: 6 } };
    pz.easier = { how: "up" };
    const pp = F.normalize(JSON.parse(JSON.stringify(project)));
    pp.game.levels = "hard | Hard";
    pp.puzzles.push(pz);
    const pl = F.compileLua(pp);
    ok(NeoLua.check(pl).length === 0 && /neo\.puzzle\["dial set"\]\(\{/.test(pl) && /n = 4,/.test(pl) && /cells = \{ "ab", "cd" \},/.test(pl) && /odd = \{ r = 2 \},/.test(pl) && !/on = true/.test(pl),
        "a preset puzzle's options reach the script (any name, any type; defaults left out)");
    ok(/hard = \{ n = 6 \}/.test(pl) && /easier = \{ how = "up" \}/.test(pl), "a preset's values by level and for Easier reach the script");
    ok(KP.read({ type: "shape" }, "{\"r\": 2}").r === 2 && KP.read({ type: "shape" }, "round") === "round", "a type the panel does not know is read as JSON or words");
    const pv = F.validate(pp, files).filter((x) => x.where && x.where.id === "dials").map((x) => x.level + ": " + x.text);
    ok(!pv.some((t) => /^error/.test(t)) && pv.some((t) => /^warning: The picture pictures\/gone\.png is missing/.test(t)), "a preset puzzle checks clean, its pictures looked for (" + pv.join(" | ") + ")");
    Object.assign(pz.kit, { n: 0, how: "sideways", gone: true });
    pz.levels.hard.n = "lots";
    const pb = F.validate(pp, files).filter((x) => x.where && x.where.id === "dials").map((x) => x.level + ": " + x.text);
    ok(pb.some((t) => /^error: .*'N' must be from 1/.test(t)) && pb.some((t) => /^error: .*'How' must be one of up, down/.test(t)) && pb.some((t) => /^warning: .*'gone' is not an option/.test(t))
        && pb.some((t) => /^error: .*'N' \(level hard\) must be a whole number/.test(t)), "caught: a preset's value out of range, not a choice, stray, and bad by level");
    pz.kind = "retired";
    ok(F.validate(pp, files).some((x) => /kind 'retired', which this editor's kit schema/.test(x.text)), "caught: a puzzle of a preset the schema does not list");
    KP.schema = saved;
    }

    // The Puzzle types page (js/kit-browser.js): every type listed, every option shown, Use's puzzles clean.
    {
        globalThis.NeoKitDocs = require("../js/kit-docs.js");
        require("../js/kit-types.js");
        globalThis.NeoFormat = F;
        globalThis.NeoZip = Z;
        const KB = require("../js/kit-browser.js");
        const names = KB.names();
        ok(KP.presetNames().every((n) => names.includes(n)) && F.PUZZLE_KINDS.every((n) => names.includes(n)) && names.includes("make") && new Set(names).size === names.length,
            "every type is listed once: the stock kinds, the base and every preset in the schema (" + names.length + " types)");
        const grouped = KB.byFamily(KB.all());
        ok(grouped.reduce((n, f) => n + f.types.length, 0) === names.length, "every type is in one family (" + grouped.map((f) => f.name + " " + f.types.length).join(", ") + ")");
        const lost = [];
        for (const n of names) {
            const t = KB.info(n);
            const shown = t.groups.flatMap((g) => g.options.map((o) => o.id));
            const want = t.kind === "preset" ? KP.options(n).map((o) => o.id) : t.kind === "stock" ? (NeoKit.OPTIONS[n] || []).concat(NeoKit.BEHAVIOR).map((o) => o[0]) : [];
            if (shown.length !== want.length || [...shown].sort().join(",") !== [...want].sort().join(",")) lost.push(n);
        }
        ok(lost.length === 0, "every option of every type shows, in its group" + (lost.length ? ": not so for " + lost.join(", ") : ""));
        const words = names.map(KB.info);
        const bare = words.filter((t) => !t.about || !t.player).map((t) => t.name);
        ok(bare.length === 0, "every type says what it is and what the player does" + (bare.length ? ": not " + bare.join(", ") : ""));
        console.log("     words from the schema: " + words.filter((t) => t.source === "schema").map((t) => t.name).join(", "));
        console.log("     words from js/kit-docs.js: " + words.filter((t) => t.source === "fallback").length + " types");
        const unused = Object.keys(NeoKitDocs.TYPES).filter((n) => !names.includes(n));
        if (unused.length) console.log("     in js/kit-docs.js but not in the schema: " + unused.join(", "));
        const finds = (q, fam) => KB.search(q, fam).map((t) => t.name);
        ok(finds("turn").includes("dials") && finds("drag").includes("jigsaw") && finds("code").includes("keypad") && finds("maze").includes("fp_maze")
            && finds("safe dial").includes("safe_dial") && finds("", "locks").every((n) => KB.info(n).family === "locks") && finds("no such words at all").length === 0,
            "search by name, by what the player does (turn, drag, code, maze) and by family");
        const bad = [];
        for (const n of names.filter((x) => KB.info(x).canUse)) {
            const pp2 = F.normalize(JSON.parse(JSON.stringify(project)));
            const z = KB.newPuzzle(pp2, n);
            if (!z || z.kind !== n) { bad.push(n + ": no puzzle made"); continue; }
            pp2.puzzles.push(z);
            const errs = F.validate(pp2, files).filter((x) => x.level === "error" && x.where && x.where.id === z.id).map((x) => x.text);
            const slips = NeoLua.check(F.compileLua(pp2));
            if (errs.length || slips.length) bad.push(n + ": " + errs.concat(slips.map((s) => "line " + s.line + " " + s.text)).join(" | "));
            if (KB.info(n).kind === "preset" && KB.info(n).start && !Object.keys(z.kit).length) bad.push(n + ": its starting example set no option");
        }
        ok(bad.length === 0, "Use makes a puzzle of every type that compiles and passes the checks" + (bad.length ? ":\n     " + bad.join("\n     ") : ""));
        const before = project.puzzles.length;
        const made = KB.trial(project, files, "keypad");
        const tm = made && await Z.read(made.bytes);
        const script = tm && tm.find(([n]) => n === F.MAIN_SCRIPT);
        ok(!!made && project.puzzles.length === before && !!script && /neo\.puzzle\.keypad\(\{/.test(F.text(script[1])) && F.text(script[1]).includes(made.trial.puzzle),
            "Try it writes a trial package of the starting example, the project left alone (" + (made ? made.name : "none") + ")");
    }

    if (outDir) {
        fs.mkdirSync(outDir, { recursive: true });
        const pkg = path.join(outDir, F.packageName(project));
        fs.writeFileSync(pkg, zip);
        const gameDir = path.join(outDir, project.game.id);
        for (const [name, data] of members) {
            fs.mkdirSync(path.dirname(path.join(gameDir, name)), { recursive: true });
            fs.writeFileSync(path.join(gameDir, name), data);
        }
        const plainTrial = { puzzle: "safe", level: "", easier: false };
        const trialPkg = path.join(outDir, F.trialName(project, plainTrial));
        fs.writeFileSync(trialPkg, Z.write(F.trialMembers(project, files, plainTrial)));
        console.log("wrote " + pkg + ", " + trialPkg + " and " + gameDir);
    }
    // Voices' custom timbres, renames into the Lua, scripts changed outside the editor (tests/voices-lua.js).
    await require("./voices-lua.js").offline(ok);
    console.log(failed ? failed + " failed" : "all held");
    process.exit(failed ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
