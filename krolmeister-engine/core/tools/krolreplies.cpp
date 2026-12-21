// Part of the Krolmeister Project (2019-2026).

// Command-line checks of the reply logic (games 1 to 11): a game program's reply routines run on test cases, and a
// reply table compared with the routines it stands for.
//
//   krolreplies <package> --program <scenarios>
//   krolreplies --reply-compare ... (below)
#include <algorithm>
#include <sstream>
#include <fstream>
#include "input/touch.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include <optional>
#include <random>
#include <vector>

#include "chunk/exelogic.h"
#include "base/json.h"
#include "media/media.h"
#include "archive/package.h"

#include "tool_common.h"

using namespace krol;
using krol::tools::extension;
using krol::tools::readText;

// A stand-in for the running game, so the reply routines taken from a game
// program can be exercised for a game the engine cannot start yet.
class FakeState final : public game::ProgramState {
public:
    uint32_t defaultFlag = 0;
    std::map<uint32_t, uint32_t> flags;
    std::map<uint32_t, bool> items;
    uint32_t level = 0;
    std::mt19937 rng{1};
    std::vector<std::string> lines;

    uint32_t flagValue(uint32_t index) override {
        auto it = flags.find(index);
        return it == flags.end() ? defaultFlag : it->second;
    }
    bool itemHeld(uint32_t index) override { return items.count(index) && items[index]; }
    uint32_t difficulty() override { return level; }
    std::mt19937& random() override { return rng; }
    void log(const std::string& line) override { lines.push_back(line); }
};

// Runs every reply and goodbye routine once per line of a scenario file.
// A line reads: <default flag value> [flag=value ...] [item=N ...] [level=N]
int runProgramCheck(const char* packagePath, const char* scenarioPath) {
    try {
        GamePackage package(openFile(packagePath));
        std::string note;
        std::unique_ptr<game::ExeLogic> logic = game::ExeLogic::load(package, note);
        if (!logic) {
            std::printf("no reply logic in this package: %s\n", note.c_str());
            return 1;
        }
        std::printf("reply routines for %zu characters, goodbye routines for %zu\n", logic->replyCharacters(),
                    logic->goodbyeCharacters());
        std::FILE* f = std::fopen(scenarioPath, "r");
        if (!f) throw Error("the scenario file could not be opened");
        char buffer[4096];
        int problems = 0;
        while (std::fgets(buffer, sizeof(buffer), f)) {
            FakeState state;
            std::string line(buffer);
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            size_t pos = 0;
            bool first = true;
            while (pos < line.size()) {
                size_t end = line.find(' ', pos);
                if (end == std::string::npos) end = line.size();
                const std::string word = line.substr(pos, end - pos);
                pos = end + 1;
                if (word.empty()) continue;
                const size_t eq = word.find('=');
                if (first) {
                    state.defaultFlag = uint32_t(std::atoi(word.c_str()));
                    first = false;
                } else if (eq != std::string::npos && word.compare(0, 5, "item=") == 0) {
                    state.items[uint32_t(std::atoi(word.c_str() + 5))] = true;
                } else if (eq != std::string::npos && word.compare(0, 6, "level=") == 0) {
                    state.level = uint32_t(std::atoi(word.c_str() + 6));
                } else if (eq != std::string::npos) {
                    state.flags[uint32_t(std::atoi(word.c_str()))] = uint32_t(std::atoi(word.c_str() + eq + 1));
                }
            }
            std::printf("> %s\n", line.c_str());
            for (size_t c = 0; c < logic->replyCharacters(); ++c) {
                std::printf("  character %zu:", c);
                for (const game::ProgramReply& r : logic->replies(state, c)) std::printf(" %s>%u", r.sound.c_str(), unsigned(r.scene));
                std::printf("\n");
            }
            for (size_t c = 0; c < logic->goodbyeCharacters(); ++c) {
                const std::optional<game::ProgramReply> bye = logic->goodbye(state, c);
                std::printf("  goodbye %zu: %s>%u\n", c, bye ? bye->sound.c_str() : "(none)", bye ? unsigned(bye->scene) : 0u);
            }
            for (const std::string& l : state.lines) {
                std::printf("  PROBLEM %s\n", l.c_str());
                ++problems;
            }
        }
        std::fclose(f);
        std::printf("problems: %d\n", problems);
        return problems ? 1 : 0;
    } catch (const std::exception& ex) {
        std::printf("FAILED %s\n", ex.what());
        return 1;
    }
}

// Whether a reply table gives what the reply routines give: both run side by side over many seeded states of the
// flags, items and difficulty, for every character; every reply, in order, and every scene must agree.
//
//   krolreplies --reply-compare GAME_NUMBER TABLE PROGRAM [--states N] [--seed S] [--entry GAME_ID]
//
// TABLE is a JSON file holding "reply_logic" (and, for a program that is not a package, "exe": the manifest section
// that describes it), or a .krolsup file (with --entry, the entry of that game). PROGRAM is a package carrying the
// program, or the program's bytes as the "exe" section describes them.
namespace {

struct CompareState final : public game::ProgramState {
    uint64_t seed = 0;
    std::map<uint32_t, uint32_t> forced;
    std::map<uint32_t, bool> forcedItems;
    int forcedLevel = -1;
    std::mt19937 rng{1};
    std::vector<std::string> lines;

    static uint64_t mix(uint64_t x) {
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }
    uint32_t flagValue(uint32_t index) override {
        if (auto it = forced.find(index); it != forced.end()) return it->second;
        const uint64_t h = mix(seed * 7919 + index);
        const uint32_t pick = uint32_t(h % 100);
        if (pick < 50) return 0;
        if (pick < 85) return 1;
        if (pick < 91) return 2;
        return uint32_t(h >> 32);
    }
    bool itemHeld(uint32_t index) override {
        if (auto it = forcedItems.find(index); it != forcedItems.end()) return it->second;
        return (mix(seed * 104729 + index) >> 7) & 1;
    }
    uint32_t difficulty() override {
        if (forcedLevel >= 0) return uint32_t(forcedLevel);
        const uint64_t h = mix(seed * 31337);
        return h % 10 < 9 ? uint32_t(h % 3) : uint32_t(h >> 40);
    }
    std::mt19937& random() override { return rng; }
    void log(const std::string& line) override { lines.push_back(line); }
};

std::string describe(const std::vector<game::ProgramReply>& list) {
    std::string out;
    for (const game::ProgramReply& r : list) out += " " + r.sound + ">" + std::to_string(r.scene) + (r.text.empty() ? "" : "+text");
    return out.empty() ? " (none)" : out;
}

bool same(const std::vector<game::ProgramReply>& a, const std::vector<game::ProgramReply>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].sound != b[i].sound || a[i].scene != b[i].scene || a[i].text != b[i].text) return false;
    }
    return true;
}

}  // namespace

int runReplyCompare(int argc, char** argv) {
    try {
        const int game = std::atoi(argv[2]);
        size_t states = 20000;
        uint64_t seed = 1;
        std::string entryId;
        for (int i = 5; i < argc; ++i) {
            if (!std::strcmp(argv[i], "--states") && i + 1 < argc) states = size_t(std::atoll(argv[++i]));
            else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = uint64_t(std::atoll(argv[++i]));
            else if (!std::strcmp(argv[i], "--entry") && i + 1 < argc) entryId = argv[++i];
        }
        const Json doc = Json::parse(readText(argv[3]));
        const Json* entry = &doc;
        if (!doc["entries"].isNull()) {
            entry = nullptr;
            for (const Json& e : doc["entries"].array) {
                if (e["game"].str() == entryId) entry = &e;
            }
            if (!entry) throw Error("the supplement has no entry for " + entryId);
        }
        const Json& tableJson = (*entry)["reply_logic"];
        std::unique_ptr<game::ExeLogic> program;
        const std::string programPath = argv[4];
        if (extension(programPath) == "krolpkg") {
            GamePackage package(openFile(programPath));
            std::string note;
            program = game::ExeLogic::load(package, note);
            if (!program || program->fromSupplement()) throw Error("the package carries no program reply logic: " + note);
        } else {
            program = game::ExeLogic::fromProgram((*entry)["exe"], openFile(programPath)->readAll());
        }
        // (The reply rules of games 1 to 11, as their packages' layouts give them: the scene 11 bytes after the sound's
        // name in games 1 and 2, 34 in 3 to 11; game 2's item values; games 1 to 5's copied texts.)
        const auto applyRules = [game](game::ExeLogic& logic) {
            logic.applyGameRules(game >= 1 && game <= 2 ? 11 : game >= 3 && game <= 11 ? 34 : 0, game == 2, game >= 1 && game <= 5);
        };
        applyRules(*program);
        std::unique_ptr<game::ExeLogic> table = game::ExeLogic::fromTable(tableJson);
        applyRules(*table);
        std::printf("program: %zu reply and %zu goodbye routines; table: %zu and %zu\n", program->replyCharacters(),
                    program->goodbyeCharacters(), table->replyCharacters(), table->goodbyeCharacters());
        int problems = 0;
        if (program->replyCharacters() != table->replyCharacters() || program->goodbyeCharacters() != table->goodbyeCharacters()) {
            std::printf("MISMATCH in the number of characters\n");
            ++problems;
        }

        // The tests the table holds, so that half the states are made to meet one line's tests (the rest at random).
        struct Wanted {
            int kind;  // 0 flag, 1 item, 2 difficulty
            uint32_t index;
            std::string op;
            int64_t value;
        };
        std::vector<std::vector<Wanted>> terms;
        for (const char* part : {"replies", "goodbyes"}) {
            for (const Json& r : tableJson[part].array) {
                for (const Json& l : r["lines"].array) {
                    std::vector<const Json*> lineTerms;
                    if (!l["tests"].isNull()) lineTerms.push_back(&l["tests"]);
                    for (const Json& t : l["any"].array) lineTerms.push_back(&t);
                    for (const Json* t : lineTerms) {
                        std::vector<Wanted> w;
                        for (const Json& test : t->array) {
                            if (!test["random_mod"].isNull() || !test["and"].isNull()) continue;
                            const int kind = !test["flag"].isNull() ? 0 : !test["item"].isNull() ? 1 : 2;
                            w.push_back({kind, uint32_t(kind == 0 ? test["flag"].integer() : test["item"].integer()),
                                         test["op"].str(), test["value"].integer()});
                        }
                        terms.push_back(std::move(w));
                    }
                }
            }
        }

        std::map<std::string, size_t> offered;  // "character/sound/scene" -> times
        size_t compared = 0;
        const size_t characters = std::max(program->replyCharacters(), program->goodbyeCharacters());
        for (size_t k = 0; k < states; ++k) {
            CompareState base;
            base.seed = seed * 1000003 + k;
            if (k % 2 == 1 && !terms.empty()) {
                const std::vector<Wanted>& w = terms[CompareState::mix(base.seed) % terms.size()];
                for (const Wanted& t : w) {
                    // a value that meets the test (the first test of an element wins; the comparison does the rest)
                    int64_t v = t.value;
                    if (t.op == "!=") v = t.value + 1 + int64_t(CompareState::mix(base.seed + t.index) % 2);
                    else if (t.op == "<" || t.op == "<u") v = t.value - 1;
                    else if (t.op == ">" || t.op == ">u") v = t.value + 1;
                    if (t.kind == 0 && !base.forced.count(t.index)) base.forced[t.index] = uint32_t(v);
                    if (t.kind == 1 && !base.forcedItems.count(t.index)) {
                        const auto& rules = tableJson["storage"]["items"];
                        base.forcedItems[t.index] = uint32_t(v) == uint32_t(rules["held"].integer(1));
                    }
                    if (t.kind == 2 && base.forcedLevel < 0) base.forcedLevel = int(v & 0xFFFF);
                }
            }
            for (size_t c = 0; c < characters; ++c) {
                for (int bye = 0; bye < 2; ++bye) {
                    CompareState a = base, b = base;
                    a.rng.seed(uint32_t(base.seed + c * 17 + size_t(bye)));
                    b.rng.seed(uint32_t(base.seed + c * 17 + size_t(bye)));
                    std::vector<game::ProgramReply> ra, rb;
                    if (bye) {
                        if (auto x = program->goodbye(a, c)) ra.push_back(*x);
                        if (auto x = table->goodbye(b, c)) rb.push_back(*x);
                    } else {
                        ra = program->replies(a, c);
                        rb = table->replies(b, c);
                    }
                    ++compared;
                    for (const game::ProgramReply& r : rb) {
                        ++offered[std::string(bye ? "goodbye " : "") + std::to_string(c) + "/" + r.sound + "/" + std::to_string(r.scene)];
                    }
                    if (!same(ra, rb) || a.lines.size() != b.lines.size()) {
                        if (problems < 20) {
                            std::printf("MISMATCH state %zu, %s %zu:\n  program:%s%s\n  table:  %s%s\n", k, bye ? "goodbye" : "character", c,
                                        describe(ra).c_str(), a.lines.empty() ? "" : ("  [" + a.lines[0] + "]").c_str(),
                                        describe(rb).c_str(), b.lines.empty() ? "" : ("  [" + b.lines[0] + "]").c_str());
                        }
                        ++problems;
                    }
                }
            }
        }
        size_t lines = 0, never = 0;
        for (const char* part : {"replies", "goodbyes"}) {
            size_t c = 0;
            for (const Json& r : tableJson[part].array) {
                for (const Json& l : r["lines"].array) {
                    ++lines;
                    const std::string key = std::string(std::strcmp(part, "goodbyes") ? "" : "goodbye ") + std::to_string(c) + "/" +
                                            l["sound"].str() + "/" + std::to_string(l["scene"].integer());
                    if (!offered.count(key)) {
                        ++never;
                        std::printf("  never offered in these states: %s\n", key.c_str());
                    }
                }
                ++c;
            }
        }
        std::printf("%zu states, %zu routine runs compared; %zu table lines, %zu offered at least once; mismatches: %d\n", states,
                    compared, lines, lines - never, problems);
        return problems ? 1 : 0;
    } catch (const std::exception& ex) {
        std::printf("FAILED %s\n", ex.what());
        return 1;
    }
}

int main(int argc, char** argv) {
    if (argc >= 4 && !std::strcmp(argv[2], "--program")) return runProgramCheck(argv[1], argv[3]);
    if (argc >= 5 && !std::strcmp(argv[1], "--reply-compare")) return runReplyCompare(argc, argv);
    std::fprintf(stderr, "usage: krolreplies <package> --program <scenarios>\n"
                         "       krolreplies --reply-compare GAME TABLE PROGRAM [--states N] [--seed S] [--entry ID]\n");
    return 2;
}
