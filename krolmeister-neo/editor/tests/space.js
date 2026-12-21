// Part of the Krolmeister Project (2019-2026).
// Panoramas and 3D models in the editor, checked without a browser: the sample samples/lighthouse compiled (a cube
// panorama with facings as directions, places by box and by polygon, a sketch room, a sphere with layers on the
// sphere and on the screen, a Turn the view step, an item looked at closely with regions and a hidden part, a
// turn_model puzzle) and checked clean; a panorama's kind told by its picture's shape; models read from OBJ, glTF
// and GLB alike (the engine test game's box, written all three ways, has the same parts and triangles each way);
// the view's math (a direction to the screen and back; a facing's rectangle as directions); a model drawn and picked
// (turned over, the keyhole underneath); and each check caught on a broken copy (a missing or misshapen panorama, a
// cube's face not square, a missing model or texture, too many triangles, a region on a part the model lacks, a
// place with no size, a place by direction on a flat scene). With KROLNEO and FONTS, the sample is written out as a
// game folder and played to its win by its walkthrough.
//
//   node tests/space.js [KROLNEO FONTS OUT [--runtime DIR]]
"use strict";
const fs = require("fs");
const path = require("path");
const { spawnSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");
const S = globalThis.NeoSpace;
const NeoLua = globalThis.NeoLua;

const args = process.argv.slice(2);
const ri = args.indexOf("--runtime");
const runtime = ri >= 0 ? args.splice(ri, 2)[1] : null;
const [krolneo, fonts, out] = args;

let failed = 0;
const ok = (cond, what, detail) => {
    console.log((cond ? "ok   " : "FAIL ") + what + (cond || !detail ? "" : ": " + detail));
    if (!cond) failed++;
};
const clone = (x) => JSON.parse(JSON.stringify(x));
function readTree(dir, base) {
    const o = {};
    for (const n of fs.readdirSync(dir)) {
        const full = path.join(dir, n), rel = base ? base + "/" + n : n;
        if (fs.statSync(full).isDirectory()) Object.assign(o, readTree(full, rel));
        else o[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return o;
}

const dir = path.join(__dirname, "..", "samples", "lighthouse");
const files = readTree(dir, "");
const raw = JSON.parse(F.text(files[F.PROJECT_FILE]));
const p = F.normalize(raw);

// ── the sample compiled and checked ─────────────────────────────────────────
const lua = F.compileLua(p);
for (const s of ["panorama = {", 'picture = "pano/keeper-room.png"', "yaw = 90", "yaw = -90", "at = { 90, -15, 10, 7 }", "dirs = { -10, -4, 10, -4",
    'neo.inspect("music_box")', "neo.look(90, 0, { ms = 1500 })", "inspect = {", 'file = "models/music-box.obj"', "regions = {", 'part = "keyhole"',
    "face = { 0, -1, 0 }", "visible = function() return", 'at = { 40, 22, 12, 6 }', "neo.puzzle.turn_model(", 'model = "models/lens.glb"']) {
    ok(lua.includes(s), "the compiled script holds " + s);
}
const slips = NeoLua.check(lua);
ok(slips.length === 0, "the compiled script reads as Lua", slips.map((x) => x.line + ": " + x.text).join("; "));
const clean = F.validate(p, files).filter((x) => x.level !== "note");
ok(clean.length === 0, "the sample checks clean", clean.map((x) => x.level + ": " + x.text).join(" | "));
ok(F.STEPS.look && F.STEPS.look_at && F.STEPS.inspect && F.STEPS.model_part, "the steps are offered");
const members = F.packageMembers(p, files).map(([n]) => n);
for (const f of ["models/music-box.obj", "models/music-box.mtl", "models/music-box.png", "models/lens.glb", "pano/lantern.png"]) ok(members.includes(f), "the package holds " + f);
ok(!members.some((n) => /^build\//.test(n) || /\.py$/.test(n)), "the package leaves out the art script and build/");
const reach = F.reachability(p, files);
ok(reach.items.has("brass_key"), "the key given by a model's region counts as reached");

// ── a panorama's kind ───────────────────────────────────────────────────────
const kind = (pn) => S.panoramaKind(Object.assign(S.newPanorama(), pn), files);
const cube = kind({ picture: "pano/keeper-room.png" }), sphere = kind({ picture: "pano/lantern.png" });
ok(cube.kind === "cube" && cube.size[0] === cube.size[1] * 6 && !cube.problems.length, "a strip of six squares is a cube", JSON.stringify(cube));
ok(sphere.kind === "sphere" && sphere.size[0] === 2 * sphere.size[1] && !sphere.problems.length, "a picture twice as wide as high is a sphere", JSON.stringify(sphere));
ok(kind({ picture: "pictures/gull.png" }).kind === "sphere", "a picture of 2:1 (the gull) is read as a sphere too");
ok(kind({ picture: "" }).kind === "sketch", "a panorama with no picture is a sketch room");
ok(kind({ picture: "pictures/glow.png", kind: "sphere" }).problems.some((x) => /twice as wide/.test(x[1])), "a sphere not twice as wide as high is warned of");
ok(kind({ picture: "pictures/glow.png", kind: "cube" }).problems.some((x) => x[0] === "error" && /six square faces/.test(x[1])), "a cube that is not six squares side by side is an error");
// (A PNG's first bytes alone, for a picture of a size: what the checks read.)
const fakePng = (w, h) => { const b = new Uint8Array(33); b.set([0x89, 0x50, 0x4E, 0x47, 13, 10, 26, 10, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52]); new DataView(b.buffer).setUint32(16, w); new DataView(b.buffer).setUint32(20, h); return b; };
files["pano/thin.png"] = fakePng(4000, 80);
ok(kind({ picture: "pano/thin.png" }).kind === "cylinder" && kind({ picture: "pano/thin.png" }).problems.some((x) => /hardly tilt/.test(x[1])), "a cylinder too thin to tilt is warned of");
files["pano/tall.png"] = fakePng(300, 600);
ok(kind({ picture: "pano/tall.png" }).problems.some((x) => /taller than it is wide/.test(x[1])), "a cylinder taller than wide is warned of");
delete files["pano/thin.png"]; delete files["pano/tall.png"];
const faces = kind({ faces: { front: "pictures/glow.png", right: "pictures/glow.png", back: "pictures/glow.png", left: "pictures/glow.png", up: "pictures/glow.png", down: "pictures/gull.png" } });
ok(faces.kind === "cube" && faces.problems.some((x) => /must be square/.test(x[1])), "a cube's face that is not square is an error");

// ── the view's math ─────────────────────────────────────────────────────────
const cam = S.camera({ yaw: 30, pitch: -10, fov: 75, x: 0, y: 0, w: 1280, h: 720 });
const mid = S.project(cam, 30, -10);
ok(mid && Math.abs(mid[0] - 640) < 1e-6 && Math.abs(mid[1] - 360) < 1e-6, "the view's own direction is the screen's middle");
const back = S.unproject(cam, 200, 500);
const again = S.project(cam, back[0], back[1]);
ok(again && Math.abs(again[0] - 200) < 1e-6 && Math.abs(again[1] - 500) < 1e-6, "a point of the screen to a direction and back");
ok(S.project(cam, 210, 10) === null, "a direction behind the view is not on the screen");
const facingDirs = S.placeDirs({ rect: [540, 260, 200, 200] }, { yaw: 90, pitch: 0, fov: 80 }, [1280, 720]);
const box = S.dirBox(facingDirs);
ok(Math.abs(box[0] - 90) < 0.01 && Math.abs(box[1]) < 0.01 && box[2] > 14 && box[2] < 16, "a facing's rectangle stands where the facing looks", box.join(", "));
ok(S.placeDirs({ rect: [0, 0, 10, 10], screen: true }, { yaw: 0, pitch: 0, fov: 80 }, [1280, 720]) === null, "a place on the screen has no directions");
const poly = S.outline(cam, S.placeDirs({ at: [30, -10, 20, 10] }, null, [1280, 720]));
const pb = F.polyBox(poly);
ok(Math.abs(pb[0] + pb[2] / 2 - 640) < 2 && Math.abs(pb[1] + pb[3] / 2 - 360) < 3, "a box of directions ahead is drawn about the middle", pb.join(", "));

// ── models ──────────────────────────────────────────────────────────────────
const box3 = path.join(__dirname, "..", "..", "..", "krolmeister-engine", "tests", "neo-panoramas");
const tfiles = fs.existsSync(box3) ? readTree(box3, "") : {};
const ways = ["models/box.obj", "models/box.gltf", "models/box.glb"].map((f) => S.readModel(f, tfiles));
ok(ways.every((m) => !m.error && !m.missing.length), "the test box reads as OBJ, glTF and GLB", ways.map((m) => m.error + m.missing.join(",")).join(" | "));
ok(ways.every((m) => m.tris.length === ways[0].tris.length && m.parts.join() === ways[0].parts.join()), "the same parts and triangles each way",
    ways.map((m) => m.tris.length + ":" + m.parts.join("/")).join(" | "));
ok(ways[2].mats.some((m) => m.image && S.pngSize(m.image)), "the GLB's texture is read from inside it");
const mb = S.readModel("models/music-box.obj", files);
ok(!mb.error && ["body", "lid", "keyhole", "key"].every((x) => mb.parts.includes(x)), "the music box's parts", mb.parts.join(", "));
ok(mb.mats.some((m) => m.texture === "models/music-box.png" && m.image), "its MTL names its texture, found beside it");
// (Turned over, the middle of the picture is the keyhole; from the front, the body.)
const tex = mb.mats.map(() => null);
const under = S.drawModel(mb, 200, 200, { yaw: 0, pitch: -90, hidden: new Set(["key"]) }, tex);
const hit = S.pickModel(mb, under, 100, 100);
ok(hit && hit.part === "keyhole" && hit.normal[1] < -0.9, "turned over, the keyhole is picked underneath", JSON.stringify(hit));
const front = S.pickModel(mb, S.drawModel(mb, 200, 200, { yaw: 0, pitch: 0 }, tex), 100, 110);
ok(front && front.part === "body" && front.normal[2] > 0.9, "from the front, the body's front is picked", JSON.stringify(front));
ok(S.facingAngle(0, -90, 0, [0, -1, 0]) < 1 && S.facingAngle(0, 0, 0, [0, -1, 0]) > 89, "a side faces the player once turned to it");
ok(S.facingAngle(-90, 0, 0, [1, 0, 0]) < 1, "turned a quarter, the lens's marked side faces the player");

// ── each check caught on a broken copy ──────────────────────────────────────
const caught = (what, change, needle, level, fileChange) => {
    const q = F.normalize(clone(raw));
    const f2 = Object.assign({}, files);
    if (change) change(q);
    if (fileChange) fileChange(f2);
    const found = F.validate(q, f2).filter((x) => x.text.includes(needle) && (!level || x.level === level));
    ok(found.length > 0, "caught: " + what, "no problem saying '" + needle + "'");
};
const sceneOf = (q, id) => q.scenes.find((s) => s.id === id);
caught("a missing panorama picture", (q) => { sceneOf(q, "lantern").panorama.picture = "pano/none.png"; }, "is missing", "error");
caught("a panorama picture that is not a PNG", null, "is not a PNG", "error", (f2) => { f2["pano/lantern.png"] = new Uint8Array([1, 2, 3, 4]); });
caught("a cube that is not six squares", (q) => { sceneOf(q, "lantern").panorama.kind = "cube"; }, "six square faces", "error");
caught("a model file that is missing", (q) => { q.items[0].inspect.file = "models/none.obj"; }, "cannot be read", "error");
caught("a model of another kind", (q) => { q.items[0].inspect.file = "pictures/gull.png"; }, "not an OBJ, glTF or GLB", "error");
caught("a missing texture", null, "which is missing", "error", (f2) => { delete f2["models/music-box.png"]; });
caught("too many triangles for the game", (q) => { q.game.model_triangles = 10; }, "triangles, over the game's 10", "warning");
caught("a region on a part the model lacks", (q) => { q.items[0].inspect.regions[0].part = "drawer"; }, "names the part drawer", "error");
caught("a region with neither part nor point", (q) => { q.items[0].inspect.regions[0].part = ""; }, "neither a part nor a point", "error");
caught("a hidden part the model lacks", (q) => { q.items[0].inspect.parts[0].name = "spring"; }, "has no part spring", "error");
caught("a place with no size on the sphere", (q) => { sceneOf(q, "keeper_room").places[0].at = [0, 0, 0, 10]; }, "no size on the sphere", "error");
caught("a place by direction on a flat scene", (q) => { sceneOf(q, "storeroom").panorama = null; }, "but the scene has no panorama", "warning");
caught("an odd field of view", (q) => { sceneOf(q, "lantern").panorama.fov = 170; }, "is unusual", "warning");

// ── played in krolneo ───────────────────────────────────────────────────────
if (krolneo && fonts && out) {
    const game = path.join(out, "lighthouse");
    for (const [name, data] of F.packageMembers(p, files)) {
        fs.mkdirSync(path.dirname(path.join(game, name)), { recursive: true });
        fs.writeFileSync(path.join(game, name), data);
    }
    const run = spawnSync(krolneo, [game, "--script", path.join(dir, "tests", "walkthrough.txt"), "--fonts", fonts, "--shots", out, "--saves", path.join(out, "saves")]
        .concat(runtime ? ["--runtime", runtime] : []), { encoding: "utf8", maxBuffer: 1 << 26 });
    fs.writeFileSync(path.join(out, "lighthouse.log"), (run.stdout || "") + (run.stderr || ""));
    ok(run.status === 0, "the sample plays to its win in krolneo", "see " + path.join(out, "lighthouse.log"));
}
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
