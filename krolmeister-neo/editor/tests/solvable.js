// Part of the Krolmeister Project (2019-2026).
// Check solvable, in Node: every sample project (samples/*) compiled to a package and played through by the solver
// (krolneo --solve, a build for tests), with no route written by hand. A sample is winnable with no problem reported,
// unless its tests/solve-expect.json says what the report must hold instead (samples/broken-ends is made broken on
// purpose: a dead end, a puzzle that cannot be solved, a scene no route reaches). The model of js/solvability.js is
// checked against each report: its problems, each with what it opens, and the route's steps.
//     node tests/solvable.js KROLNEO FONTS OUT [--runtime DIR] [--only NAME]
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");
const Z = require("../js/zip.js");
globalThis.NeoTheme = require("../js/theme.js");
require("../js/look.js");
const SV = require("../js/solvability.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const opt = (name) => (rest.includes(name) ? rest[rest.indexOf(name) + 1] : null);
if (!krolneo || !fonts || !outArg) { console.error("node tests/solvable.js KROLNEO FONTS OUT [--runtime DIR] [--only NAME]"); process.exit(2); }
const out = path.resolve(outArg);
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };

function readTree(dir, base) {
    const files = {};
    for (const name of fs.readdirSync(dir)) {
        const full = path.join(dir, name);
        const rel = base ? base + "/" + name : name;
        if (fs.statSync(full).isDirectory()) Object.assign(files, readTree(full, rel));
        else files[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return files;
}

const samples = path.join(__dirname, "..", "samples");
for (const name of fs.readdirSync(samples).sort()) {
    const dir = path.join(samples, name);
    if (!fs.existsSync(path.join(dir, F.PROJECT_FILE))) continue;
    if (opt("--only") && name !== opt("--only")) continue;
    const files = readTree(dir, "");
    const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
    const errors = F.validate(project, files).filter((p) => p.level === "error");
    ok(errors.length === 0, name + ": the project has no errors" + (errors.length ? " (" + errors[0].text + ")" : ""));
    const pkg = path.join(out, name + ".krolpkg");
    fs.mkdirSync(out, { recursive: true });
    fs.writeFileSync(pkg, Z.write(F.packageMembers(project, files)));
    const expectPath = path.join(dir, "tests", "solve-expect.json");
    const expect = fs.existsSync(expectPath) ? JSON.parse(fs.readFileSync(expectPath, "utf8")) : { winnable: true };
    const args = [pkg, "--fonts", fonts, "--solve", path.join(out, name)];
    if (opt("--runtime")) args.push("--runtime", opt("--runtime"));
    for (const [k, v] of Object.entries(expect.options || {})) args.push("--solve-option", k + "=" + v);
    const walk = path.join(dir, "tests", "walkthrough.txt");
    if (fs.existsSync(walk)) args.push("--compare", walk);
    let log = "";
    try { log = execFileSync(krolneo, args, { encoding: "utf8", maxBuffer: 64 << 20 }); } catch (e) { log = String(e.stdout || ""); }
    const reportPath = path.join(out, name, "solve-report.json");
    ok(fs.existsSync(reportPath), name + ": the solver wrote its report");
    if (!fs.existsSync(reportPath)) continue;
    const report = JSON.parse(fs.readFileSync(reportPath, "utf8"));
    const problems = SV.problems(report);
    const kinds = problems.map((p) => p.kind);
    // (A dead end the solver searched again from scratch and found a way out of: something it reused was wrong.)
    const disagreed = (report.rechecks && report.rechecks.disagreed) || 0;
    ok(disagreed === 0, name + ": every dead end searched again agrees" + (disagreed ? " (" + disagreed + " did not: " +
        report.rechecks.disagreements.map((d) => d.at + " after " + d.step).slice(0, 3).join("; ") + ")" : ""));
    ok(!!report.winnable === !!expect.winnable, name + ": " + (expect.winnable ? "winnable" : "not winnable, as made") + " (" + SV.summary(report) + ")");
    const compared = (log.match(/^actions: .*$/m) || [""])[0];
    if (compared) console.log("     " + compared);
    if (expect.problems) {
        for (const k of expect.problems) ok(kinds.includes(k), name + ": the report holds a " + k);
        for (const u of expect.unreached || []) ok(problems.some((p) => p.kind === "unreached" && p.target && p.target.id === u), name + ": " + u + " is reported as reached by no route");
        for (const z of expect.unsolved || []) ok((report.puzzles || []).some((p) => p.id === z && !p.solved && p.proven), name + ": the puzzle " + z + " is proven unsolvable");
        const dead = problems.find((p) => p.kind === "dead end");
        if (expect.problems.includes("dead end")) {
            ok(dead && dead.target && dead.target.kind === "scene" && dead.lines && dead.lines.length > 0, name + ": the dead end names its scene and the way there");
            if (expect.dead_end_step) ok(dead && dead.text.includes(expect.dead_end_step), name + ": the dead end is the step " + expect.dead_end_step);
        }
    } else {
        const bad = problems.filter((p) => p.level === "error");
        ok(bad.length === 0, name + ": no problems" + (bad.length ? " (" + bad.map((p) => p.text).slice(0, 3).join("; ") + ")" : ""));
    }
    if (report.winnable) {
        const steps = SV.steps(report);
        ok(steps.length > 0 && steps[steps.length - 1].upto === report.route.lines.length, name + ": the route's steps cover its lines");
        // The route found plays back in krolneo as a plain script, to the win.
        let back = "", code = 0;
        const replay = [pkg, "--fonts", fonts, "--script", path.join(out, name, "solve-route.txt")];
        if (opt("--runtime")) replay.push("--runtime", opt("--runtime"));
        try { back = execFileSync(krolneo, replay, { encoding: "utf8", maxBuffer: 64 << 20 }); } catch (e) { code = e.status; back = String(e.stdout || ""); }
        ok(code === 0 && /all checks held/.test(back), name + ": the route found plays back to the win");
        // The same over the authoring link, as the editor runs it: begun, stepped, reported, and the route watched
        // in the game as it runs, to the win.
        if (!expect.problems) {
            const lines = ["wait 100", 'author {"cmd":"hello","protocol":1}', 'author {"cmd":"solve","action":"begin","options":{}}'];
            for (let i = 0; i < 300; i++) lines.push('author {"cmd":"solve","action":"step","steps":4}');
            lines.push('author {"cmd":"solve","action":"report"}');
            lines.push("author " + JSON.stringify(SV.watchCommand(report.route.lines, null, 20)));
            lines.push("wait 30000", "expect said won:");
            const script = path.join(out, name, "link.txt");
            fs.writeFileSync(script, lines.join("\n") + "\n");
            let linked = "", lcode = 0;
            const args2 = [pkg, "--fonts", fonts, "--script", script];
            if (opt("--runtime")) args2.push("--runtime", opt("--runtime"));
            try { linked = execFileSync(krolneo, args2, { encoding: "utf8", maxBuffer: 256 << 20 }); } catch (e) { lcode = e.status; linked = String(e.stdout || ""); }
            ok(/"status":"done"/.test(linked) && /\\"winnable\\":true/.test(linked), name + ": over the authoring link, the solver reports it winnable");
            ok(lcode === 0 && /all checks held/.test(linked), name + ": the route watched in the running game wins");
        }
    }
}
console.log(failed ? failed + " failed" : "all passed");
process.exit(failed ? 1 : 0);
