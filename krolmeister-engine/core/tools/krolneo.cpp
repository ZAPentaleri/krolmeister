// Part of the Krolmeister Project (2019-2026).
// NEO's test tool: runs a NEO game (a package, or a folder holding one's files) unseen and unheard, with a script of
// clicks and checks, and prints what the game says (captions, scenes, items, the journal) and its state. Only in a
// build for tests (KROL_TEST_TOOLS).
//
//   krolneo GAME [--script FILE] [--fonts FOLDER] [--saves FOLDER] [--shots FOLDER] [--frame MS] [--pointer] [--sketch-only]
//                [--runtime FOLDERS] [--kit-schema FILE] [--author FILE] [--serve] [--language ID|ask] [--system-language TAG]
//                [--solve FOLDER [--solve-option NAME=VALUE ...] [--compare SCRIPT]]
//
// GAME is a .krolpkg package or a folder with manifest.json. Typefaces are read from FOLDER (a copy of
// core/third_party/fonts; "fonts" beside where this is run if not said); without them, text is not drawn but
// everything else plays. With no script the game is run for five seconds and its state printed. With --pointer the
// game draws its own pointer (as a client without one of its own has it), for shots. With --sketch-only every scene,
// item and puzzle is drawn as if no picture existed. With --runtime the runtime's Lua is read from the folders given
// (";" between them; each part from the first that holds it) instead of the one built in, so that it can be changed
// without building again. With --kit-schema the schema of every kit preset and kind is written to FILE as JSON once
// the game has started, and nothing else is run. With --author (a build with the authoring aids, KROL_AUTHORING) each
// line of FILE is a command of the editor's authoring link (JSON, docs/spec/neo-package-format.md, "The authoring
// link"), run once the game has started, before the script: "hello" first, then a jump to a story point ("start", as
// the editor's Jump writes it) or a snapshot put back ("restore"). With --serve the script is read from the standard
// input instead of a file, a line at a time, and "<<ready>>" is printed (and the output flushed) before each line is
// read: for a program driving the game, as the editor's headless test does.
// With --language the game is played in that one of its languages (docs/spec/neo-package-format.md, "Languages and
// voices"); without it, in its first language, with no choice asked; "ask" asks as a first start does, the system's
// language being --system-language (none if not said).
// With --solve the solver (runtime/51_authoring_solver.lua) plays the game through by its own rules, with no route
// given, once the game has started (and after any --author commands), and nothing else is run: it writes FOLDER/
// solve-report.json (whether the game can be won, the endings reached, dead ends, content no route reaches, puzzles
// not solved, script errors) and FOLDER/solve-route.txt (the route found, a script for --script). Each --solve-option
// is one of the solver's settings (find_states=N, level=ID, option.no_timers=true, mode=puzzle, puzzle=ID ...; see
// the runtime part). With --compare the route's actions are counted against those of the script named (a
// walkthrough). The exit code is 0 when the game can be won (or, with mode=puzzle, the puzzle solved) and nothing is
// wrong, 1 when a problem was found, 2 for a fault.
//
// The script, one command a line ("#" begins a comment):
//   wait MS                  let the game run so long
//   click X Y                a click at a point of the screen
//   move X Y | move KEY      the pointer moved there (no click; held down if it is)
//   down KEY | down X Y      the button pressed there and held
//   up                       the button let go where the pointer is
//   drag KEY KEY | drag KEY X Y
//                            pressed on the first, moved to the second in steps, let go there
//   hold KEY MS              pressed on KEY, held so long, let go
//   click KEY                a click on a target: place:ID, item:ID, reply:N, button:menu, button:journal,
//                            button:hint, puzzle:try, puzzle:up:N, puzzle:piece:N, slot:N, menu:save, ...
//   right KEY | right X Y    a click of the right button
//   key CODE                 a key pressed by its Windows number (27 Escape, 13 Enter), let go by the next frame
//   keydown CODE | keyup CODE
//                            a key pressed and held (until its keyup), or let go
//   wheel NOTCHES            the wheel turned so many notches (less than 0: toward the player) where the pointer is
//   type TEXT                text typed
//   skip                     clicks through every caption until none is left, and through the later parts of
//                            the conversation going on as it begins (at most a minute of the game's time)
//   state                    prints the state
//   targets                  prints the keys of what can be clicked now
//   expect scene ID | expect facing ID | expect flag NAME VALUE | expect var NAME VALUE | expect item ID | expect noitem ID |
//   expect said TEXT | expect notsaid TEXT | expect target KEY | expect notarget KEY | expect talk | expect notalk |
//   expect difficulty ID | expect option ID VALUE | expect countdown shown|hidden|none |
//   expect part ID STATE | expect value ID [NAME=]VALUE | expect drawn ID X Y | expect solved ID | expect lost ID |
//   expect test WORDS is VALUE
//                            a check; "said" looks in every line the game said since the script began ("notsaid":
//                            no line holds it); "part"
//                            holds when the puzzle part's states include STATE ("normal" when none holds); "value"
//                            checks a part's value (or its value NAME); "drawn" where the part is drawn now (its top
//                            left, with its look's offset); "solved" and "lost" the flags solved.ID and
//                            lost.ID; "test" the runtime's test aid's answer to WORDS (as "test WORDS" asks)
//   author JSON              a command of the authoring link (the rest of the line, "#" kept), its answer printed
//                            as "author: ANSWER" (one line of JSON)
//   test WORDS               the runtime's test aid (neo_test) with those words, its answer printed ("test go
//                            SCENE" also closes a puzzle open)
//   shot FILE.png            the screen as it is now (drawn again first, without time passing)
//   voice FILE.wav PITCH SPEED TIMBRE FILTER TEXT
//                            a line of babble written out to listen to (FILTER "-" for none)
// The exit code is 0 when every check held, 1 when one did not (the first failure ends the run), 2 for a fault.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "game/fonts.h"
#include "game/picture_files.h"
#include "neo/babble.h"
#include "neo/files.h"
#include "neo/neogame.h"

using namespace krol;

namespace {

int frameMs = 33;
std::vector<std::string> saidLines;
// Where the pointer is, and whether its button is held (down ... up).
int pointerX = -1, pointerY = -1;
bool held = false;

void drain(neo::NeoGame& game) {
    for (const std::string& line : game.takeLog()) {
        std::cout << "  | " << line << "\n";
        saidLines.push_back(line);
    }
}

void run(neo::NeoGame& game, int ms) {
    for (int t = 0; t < ms; t += frameMs) {
        game.tick(uint32_t(frameMs));
        drain(game);
    }
}

std::vector<std::string> words(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> out;
    std::string w;
    while (in >> w) out.push_back(w);
    return out;
}

bool where(neo::NeoGame& game, const std::vector<std::string>& w, size_t at, int& x, int& y) {
    if (w.size() > at + 1 && std::isdigit(static_cast<unsigned char>(w[at][0]))) {
        x = std::atoi(w[at].c_str()), y = std::atoi(w[at + 1].c_str());
        return true;
    }
    if (w.size() <= at) return false;
    const std::string answer = game.testCall({"target", w[at]});
    if (answer.empty()) return false;
    std::istringstream in(answer);
    in >> x >> y;
    return true;
}

void click(neo::NeoGame& game, int x, int y, bool right) {
    pointerX = x, pointerY = y, held = false;
    game.pointer(x, y, false, false);
    game.tick(uint32_t(frameMs));
    game.pointer(x, y, !right, right);
    game.tick(uint32_t(frameMs));
    game.pointer(x, y, false, false);
    game.tick(uint32_t(frameMs));
    // (A frame more, for what the click started: a caption begun, a scene entered.)
    game.tick(uint32_t(frameMs));
    drain(game);
}

std::string stateLine(neo::NeoGame& game, const std::string& prefix) {
    std::istringstream in(game.testCall({"state"}));
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
    }
    return "";
}

std::string firstWord(const std::string& s) { return s.substr(0, s.find(' ')); }

// The pointer moved to a point, the button held or not, and a frame run.
void pointTo(neo::NeoGame& game, int x, int y, bool down) {
    pointerX = x, pointerY = y, held = down;
    game.pointer(x, y, down, false);
    game.tick(uint32_t(frameMs));
    drain(game);
}

// Pressed at one point, moved to another in steps a frame apart, let go there.
void drag(neo::NeoGame& game, int x1, int y1, int x2, int y2) {
    pointTo(game, x1, y1, false);
    pointTo(game, x1, y1, true);
    const int steps = 10;
    for (int i = 1; i <= steps; ++i) pointTo(game, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, true);
    pointTo(game, x2, y2, false);
    run(game, frameMs);
}

// The actions a script takes (clicks, drags, keys, text typed, holds), not counting waits, skips and checks.
int actionsIn(const std::string& path) {
    std::ifstream in(path);
    if (!in) return -1;
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        const std::vector<std::string> w = words(line.substr(0, line.find('#')));
        if (w.empty()) continue;
        static const char* const kActing[] = {"click", "right", "drag", "type", "key", "hold", "down", "keydown", "wheel"};
        for (const char* a : kActing) n += w[0] == a ? 1 : 0;
    }
    return n;
}

// Whether a JSON text has a key with the value given (as the solver writes it: no spaces).
bool jsonHas(const std::string& json, const std::string& keyValue) { return json.find(keyValue) != std::string::npos; }

int solve(neo::NeoGame& game, const std::string& folder, const std::vector<std::string>& options, const std::string& compare) {
    std::vector<std::string> begin = {"solve", "begin"};
    begin.insert(begin.end(), options.begin(), options.end());
    const std::string begun = game.testCall(begin);
    if (begun != "begun") {
        std::cerr << "the solver did not begin: " << begun << " (a build without runtime/51_authoring_solver.lua?)\n";
        return 2;
    }
    std::string status;
    for (int n = 0;; ++n) {
        status = game.testCall({"solve", "step"});
        if (status.rfind("running", 0) != 0) break;
        if (n % 25 == 0) std::cout << "  " << status << std::endl;
    }
    game.takeLog();
    std::cout << "solver: " << status << "\n";
    if (status != "done") return 2;
    const std::string report = game.testCall({"solve", "report"});
    const std::string route = game.testCall({"solve", "route"});
    std::filesystem::create_directories(folder);
    std::ofstream(folder + "/solve-report.json", std::ios::binary) << report << "\n";
    if (!route.empty()) std::ofstream(folder + "/solve-route.txt", std::ios::binary) << route;
    const bool puzzleMode = jsonHas(report, "\"mode\":\"puzzle");
    const bool winnable = jsonHas(report, "\"winnable\":true");
    const bool problems = !jsonHas(report, "\"problems\":[]");
    std::cout << "report: " << folder << "/solve-report.json\n";
    if (!route.empty()) std::cout << "route: " << folder << "/solve-route.txt\n";
    if (!puzzleMode) std::cout << (winnable ? "winnable" : "not winnable") << "\n";
    if (!compare.empty() && !route.empty()) {
        const int found = actionsIn(folder + "/solve-route.txt"), written = actionsIn(compare);
        std::cout << "actions: route found " << found << ", " << compare << " " << written << "\n";
    }
    if (problems) std::cout << "problems found: see the report\n";
    if (puzzleMode) return problems ? 1 : 0;
    return winnable && !problems ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "krolneo GAME [--script FILE] [--fonts FOLDER] [--saves FOLDER] [--shots FOLDER] [--frame MS] [--pointer] [--sketch-only]"
                     " [--runtime FOLDERS] [--kit-schema FILE] [--author FILE] [--serve]\n";
        return 2;
    }
    std::string gamePath = argv[1], scriptPath, fonts = "fonts", saves, shots = ".", kitSchema;
    bool pointer = false, sketchOnly = false, serve = false;
    std::vector<std::string> authorFiles;
    std::string solveFolder, compareScript;
    std::vector<std::string> solveOptions;
    std::string language = "first", systemLanguage;
    for (int i = 2; i < argc; i += 2) {
        const std::string opt = argv[i];
        if (opt == "--pointer" || opt == "--sketch-only" || opt == "--serve") {
            (opt == "--pointer" ? pointer : opt == "--serve" ? serve : sketchOnly) = true;
            --i;
            continue;
        }
        if (i + 1 >= argc) {
            std::cerr << "option " << opt << " needs a value\n";
            return 2;
        }
        if (opt == "--script") scriptPath = argv[i + 1];
        else if (opt == "--fonts") fonts = argv[i + 1];
        else if (opt == "--saves") saves = argv[i + 1];
        else if (opt == "--shots") shots = argv[i + 1];
        else if (opt == "--frame") frameMs = std::max(1, std::atoi(argv[i + 1]));
        else if (opt == "--runtime") neo::NeoGame::runtimeFrom(argv[i + 1]);
        else if (opt == "--kit-schema") kitSchema = argv[i + 1];
        else if (opt == "--author") authorFiles.push_back(argv[i + 1]);
        else if (opt == "--solve") solveFolder = argv[i + 1];
        else if (opt == "--solve-option") solveOptions.push_back(argv[i + 1]);
        else if (opt == "--compare") compareScript = argv[i + 1];
        else if (opt == "--language") language = argv[i + 1];
        else if (opt == "--system-language") systemLanguage = argv[i + 1];
        else {
            std::cerr << "unknown option " << opt << "\n";
            return 2;
        }
    }
    try {
        neo::NeoGame game(neo::openFiles(gamePath));
        game.mixer().setGameClock(true);
        int faces = 0;
        for (const lua::StandInFont& face : lua::kStandInFonts) {
            std::ifstream in(fonts + "/" + face.file, std::ios::binary);
            if (!in) continue;
            game.setFont(face.kind, Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
            ++faces;
        }
        if (faces == 0) std::cout << "(no typefaces read from " << fonts << ": text is not drawn)\n";
        if (!saves.empty()) game.setSaveFolder(saves);
        game.showPointer(pointer);
        game.setSketchOnly(sketchOnly);
        game.setLanguage(systemLanguage, language == "ask" ? "" : language);
        std::cout << "game: " << game.title() << "\n";
        game.start();
        drain(game);
        if (!kitSchema.empty()) {
            const std::string json = game.testCall({"kit", "schema"});
            std::ofstream out(kitSchema, std::ios::binary);
            out << json << "\n";
            std::cout << (out ? "kit schema written: " : "kit schema not written: ") << kitSchema << "\n";
            return out && json.rfind("{", 0) == 0 ? 0 : 2;
        }
        for (const std::string& path : authorFiles) {
            std::ifstream in(path);
            if (!in) {
                std::cerr << "the authoring commands " << path << " cannot be read\n";
                return 2;
            }
            std::string command;
            while (std::getline(in, command)) {
                if (command.find_first_not_of(" \t\r") == std::string::npos) continue;
#ifdef KROL_AUTHORING
                const std::string answer = game.authorCall(command);
                std::cout << "author: " << answer << "\n";
                if (answer.find("\"ok\":false") != std::string::npos) return 2;
#else
                std::cerr << "this krolneo has no authoring link (KROL_AUTHORING)\n";
                return 2;
#endif
            }
            drain(game);
        }
        if (!solveFolder.empty()) return solve(game, solveFolder, solveOptions, compareScript);
        if (scriptPath.empty() && !serve) {
            run(game, 5000);
            std::cout << game.testCall({"state"}) << "\n";
            return 0;
        }
        std::ifstream scriptFile;
        if (!serve) {
            scriptFile.open(scriptPath);
            if (!scriptFile) {
                std::cerr << "the script " << scriptPath << " cannot be read\n";
                return 2;
            }
        }
        std::istream& script = serve ? std::cin : scriptFile;
        std::string line;
        int number = 0;
        while ((!serve || (std::cout << "<<ready>>" << std::endl)) && std::getline(script, line)) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t hash = line.find('#');
            const std::string bare = hash == std::string::npos ? line : line.substr(0, hash);
            const std::vector<std::string> w = words(bare);
            if (w.empty()) continue;
            std::cout << "> " << bare << "\n";
            const std::string& cmd = w[0];
            auto fail = [&](const std::string& why) {
                std::cout << "FAILED line " << number << ": " << why << "\n" << game.testCall({"state"}) << "\n";
                return 1;
            };
            if (cmd == "wait") {
                run(game, w.size() > 1 ? std::atoi(w[1].c_str()) : 1000);
            } else if (cmd == "click" || cmd == "right") {
                game.tick(uint32_t(frameMs));  // (the targets of the frame now)
                drain(game);
                int x = 0, y = 0;
                if (!where(game, w, 1, x, y)) return fail("nothing to click: " + (w.size() > 1 ? w[1] : std::string()) +
                                                         "\n  targets: " + game.testCall({"targets"}));
                click(game, x, y, cmd == "right");
            } else if (cmd == "move") {
                game.tick(uint32_t(frameMs));
                drain(game);
                int x = 0, y = 0;
                if (!where(game, w, 1, x, y)) return fail("nowhere to move to: " + (w.size() > 1 ? w[1] : std::string()));
                pointTo(game, x, y, held);
                run(game, frameMs);
            } else if (cmd == "down") {
                game.tick(uint32_t(frameMs));
                drain(game);
                int x = 0, y = 0;
                if (!where(game, w, 1, x, y)) return fail("nothing to press: " + (w.size() > 1 ? w[1] : std::string()) +
                                                         "\n  targets: " + game.testCall({"targets"}));
                pointTo(game, x, y, false);
                pointTo(game, x, y, true);
                run(game, frameMs);
            } else if (cmd == "up") {
                pointTo(game, pointerX, pointerY, false);
                run(game, frameMs);
            } else if (cmd == "drag") {
                game.tick(uint32_t(frameMs));
                drain(game);
                int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
                if (!where(game, w, 1, x1, y1)) return fail("nothing to drag: " + (w.size() > 1 ? w[1] : std::string()) +
                                                           "\n  targets: " + game.testCall({"targets"}));
                const size_t to = (w.size() > 2 && std::isdigit(static_cast<unsigned char>(w[1][0]))) ? 3 : 2;
                if (!where(game, w, to, x2, y2)) return fail("nowhere to drag to: " + (w.size() > to ? w[to] : std::string()) +
                                                            "\n  targets: " + game.testCall({"targets"}));
                drag(game, x1, y1, x2, y2);
            } else if (cmd == "hold" && w.size() > 2) {
                game.tick(uint32_t(frameMs));
                drain(game);
                int x = 0, y = 0;
                if (!where(game, w, 1, x, y)) return fail("nothing to hold: " + w[1] + "\n  targets: " + game.testCall({"targets"}));
                pointTo(game, x, y, false);
                pointTo(game, x, y, true);
                run(game, std::atoi(w[2].c_str()));
                pointTo(game, x, y, false);
                run(game, frameMs);
            } else if (cmd == "key" && w.size() > 1) {
                const int code = std::atoi(w[1].c_str());
                game.keyboard({input::KeyAction{input::KeyAction::Key, code, true, ""}});
                run(game, frameMs);
                game.keyboard({input::KeyAction{input::KeyAction::Key, code, false, ""}});
            } else if (cmd == "wheel" && w.size() > 1) {
                game.wheel(std::atoi(w[1].c_str()) * 120);
                run(game, frameMs);
            } else if ((cmd == "keydown" || cmd == "keyup") && w.size() > 1) {
                game.keyboard({input::KeyAction{input::KeyAction::Key, std::atoi(w[1].c_str()), cmd == "keydown", ""}});
                run(game, frameMs);
            } else if (cmd == "type") {
                const std::string text = bare.substr(bare.find("type") + 5);
                game.keyboard({input::KeyAction{input::KeyAction::Text, 0, false, text}});
                run(game, frameMs);
            } else if (cmd == "skip") {
                const std::string talk = game.testCall({"talking"});
                for (int i = 0; i < 600 && game.testCall({"saying", talk}) != ""; ++i) {
                    int x = 0, y = 0;
                    if (where(game, {"", "caption"}, 1, x, y)) click(game, x, y, false);
                    else run(game, 100);
                }
                run(game, frameMs * 2);
            } else if (cmd == "state") {
                std::cout << game.testCall({"state"}) << "\n";
            } else if (cmd == "targets") {
                game.tick(uint32_t(frameMs));
                drain(game);
                std::cout << game.testCall({"targets"}) << "\n";
            } else if (cmd == "test") {
                std::cout << game.testCall(std::vector<std::string>(w.begin() + 1, w.end())) << "\n";
                drain(game);
            } else if (cmd == "author") {
#ifdef KROL_AUTHORING
                const size_t at = line.find("author") + 6;
                std::cout << "author: " << game.authorCall(line.substr(at)) << "\n";
                drain(game);
#else
                return fail("this krolneo has no authoring link (KROL_AUTHORING)");
#endif
            } else if (cmd == "voice" && w.size() > 6) {
                neo::Voice voice;
                voice.pitch = std::atof(w[2].c_str());
                voice.speed = std::atof(w[3].c_str());
                voice.timbre = w[4];
                std::string text;
                for (size_t i = 6; i < w.size(); ++i) text += (i > 6 ? " " : "") + w[i];
                const Sound s = neo::babble(text, voice, w[5] == "-" ? "" : w[5]);
                const std::string wav = neo::waveBytes(s);
                std::ofstream out(shots + "/" + w[1], std::ios::binary);
                out.write(wav.data(), std::streamsize(wav.size()));
                std::cout << "  " << s.samples.size() * 1000 / std::max(1u, s.sampleRate) << " ms: " << shots << "/" << w[1] << "\n";
            } else if (cmd == "shot" && w.size() > 1) {
                game.tick(0);
                drain(game);
                const std::string png = game::encodePng(game.screen());
                std::ofstream out(shots + "/" + w[1], std::ios::binary);
                out.write(png.data(), std::streamsize(png.size()));
                std::cout << (out ? "  shot " : "  shot not written: ") << shots << "/" << w[1] << "\n";
            } else if (cmd == "expect" && w.size() > 1) {
                const std::string& what = w[1];
                const std::string arg = w.size() > 2 ? w[2] : "";
                if (what == "scene") {
                    const std::string now = firstWord(stateLine(game, "scene="));
                    if (now != arg) return fail("scene is " + now + ", not " + arg);
                } else if (what == "facing") {
                    const std::string s = stateLine(game, "scene=");
                    const size_t at = s.find("facing=");
                    const std::string now = at == std::string::npos ? "" : firstWord(s.substr(at + 7));
                    if (now != arg) return fail("facing is " + now + ", not " + arg);
                } else if (what == "test") {
                    // (expect test WORDS... is VALUE: the test aid's answer to the words is the value, the rest of the
                    // line after "is".)
                    std::vector<std::string> asked;
                    size_t at = 2;
                    for (; at < w.size() && w[at] != "is"; ++at) asked.push_back(w[at]);
                    std::string want;
                    for (size_t k = at + 1; k < w.size(); ++k) want += (want.empty() ? "" : " ") + w[k];
                    const std::string now = game.testCall(asked);
                    if (now != want) return fail("test answers " + now + ", not " + want);
                } else if (what == "flag") {
                    const std::string now = game.testCall({"flag", arg});
                    const std::string want = w.size() > 3 ? w[3] : "true";
                    if (now != want) return fail("flag " + arg + " is " + now + ", not " + want);
                } else if (what == "var") {
                    const std::string now = game.testCall({"var", arg});
                    const std::string want = w.size() > 3 ? w[3] : "nil";
                    if (now != want) return fail("var " + arg + " is " + now + ", not " + want);
                } else if (what == "difficulty") {
                    const std::string now = game.testCall({"difficulty"});
                    if (now != arg) return fail("difficulty is " + now + ", not " + arg);
                } else if (what == "countdown") {
                    const std::string now = game.testCall({"countdown"});
                    if (now != arg) return fail("the countdown is " + now + ", not " + arg);
                } else if (what == "option") {
                    const std::string now = game.testCall({"option", arg});
                    const std::string want = w.size() > 3 ? w[3] : "true";
                    if (now != want) return fail("option " + arg + " is " + now + ", not " + want);
                } else if (what == "item" || what == "noitem") {
                    const bool has = game.testCall({"has", arg}) == "1";
                    if (has != (what == "item")) return fail(std::string("item ") + arg + (has ? " is carried" : " is not carried"));
                } else if (what == "said" || what == "notsaid") {
                    const std::string text = bare.substr(bare.find(what) + what.size() + 1);
                    bool found = false;
                    for (const std::string& l : saidLines) found = found || l.find(text) != std::string::npos;
                    if (!found && what == "said") return fail("nothing said holds: " + text);
                    if (found && what == "notsaid") return fail("a line said holds: " + text);
                } else if (what == "target" || what == "notarget") {
                    game.tick(uint32_t(frameMs));
                    drain(game);
                    const bool there = !game.testCall({"target", arg}).empty();
                    if (there != (what == "target")) return fail("target " + arg + (there ? " is there" : " is not there"));
                } else if (what == "part" && w.size() > 3) {
                    game.tick(uint32_t(frameMs));
                    drain(game);
                    const std::string states = game.testCall({"kit", "part", arg});
                    const std::vector<std::string> on = words(states);
                    if (std::find(on.begin(), on.end(), w[3]) == on.end()) return fail("part " + arg + " is " + states + ", not " + w[3]);
                } else if (what == "value" && w.size() > 3) {
                    const size_t eq = w[3].find('=');
                    const std::string name = eq == std::string::npos ? "value" : w[3].substr(0, eq);
                    const std::string want = eq == std::string::npos ? w[3] : w[3].substr(eq + 1);
                    const std::string now = game.testCall({"kit", "value", arg, name});
                    if (now != want) return fail("the " + name + " of part " + arg + " is " + now + ", not " + want);
                } else if (what == "drawn" && w.size() > 4) {
                    const std::string now = game.testCall({"kit", "drawn", arg});
                    const std::string want = w[3] + " " + w[4];
                    if (now != want) return fail("part " + arg + " is drawn at " + now + ", not " + want);
                } else if (what == "solved" || what == "lost") {
                    const std::string now = game.testCall({"flag", what + "." + arg});
                    if (now != "true") return fail("flag " + what + "." + arg + " is " + now);
                } else if (what == "talk" || what == "notalk") {
                    const bool talking = stateLine(game, "talk=").rfind("-", 0) != 0;
                    if (talking != (what == "talk")) return fail(talking ? "a conversation goes on" : "no conversation goes on");
                } else if (what == "knows" || what == "noknows" || what == "deduced" || what == "nodeduced" || what == "document" || what == "nodocument") {
                    // (A fact known, a deduction made, a document kept.)
                    const bool no = what.rfind("no", 0) == 0;
                    const std::string word = no ? what.substr(2) : what;
                    const bool holds = game.testCall({word, arg}) == "1";
                    if (holds == no) return fail(word + " " + arg + (holds ? " holds" : " does not hold"));
                } else if (what == "knowledge") {
                    // (The game's knowledge and documents audited: every deduction made, every page and spot there.)
                    const std::string now = game.testCall({"knowledge"});
                    if (now.rfind("ok", 0) != 0) return fail(now);
                } else if (what == "reading") {
                    // (The document open in the reader and, if given, its page: "reading ID [PAGE]", or "reading none".)
                    const std::vector<std::string> now = words(game.testCall({"reading"}));
                    const std::string id = now.empty() ? "none" : now[0];
                    if (id != arg) return fail("reading " + id + ", not " + arg);
                    if (w.size() > 3 && (now.size() < 2 || now[1] != w[3])) return fail("reading page " + (now.size() > 1 ? now[1] : "-") + ", not " + w[3]);
                } else if (what == "answer") {
                    // (What the runtime's test words answer: "expect answer WORD [ARG...] = TEXT".)
                    size_t eq = 2;
                    while (eq < w.size() && w[eq] != "=") ++eq;
                    if (eq >= w.size()) return fail("expect answer needs '= TEXT'");
                    std::string want;
                    for (size_t i = eq + 1; i < w.size(); ++i) want += (i > eq + 1 ? " " : "") + w[i];
                    game.tick(uint32_t(frameMs));
                    drain(game);
                    const std::string now = game.testCall(std::vector<std::string>(w.begin() + 2, w.begin() + long(eq)));
                    if (now != want) return fail(w[2] + " answers " + now + ", not " + want);
                } else {
                    return fail("unknown check: " + what);
                }
                std::cout << "  ok\n";
            } else {
                return fail("unknown command: " + cmd);
            }
        }
        std::cout << game.testCall({"state"}) << "\nall checks held\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "fault: " << ex.what() << "\n";
        return 2;
    }
}
