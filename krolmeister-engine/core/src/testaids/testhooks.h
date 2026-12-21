// Part of the Krolmeister Project (2019-2026).

// (Test tools only: built when KROL_TEST_TOOLS is defined, never into a client.) What the content survey counts while
// krolrun's "loadcheck" runs with KROL_SURVEY set: every name the engine asks of the resources, every text a reader
// takes from a record or boot field, the bytes each reader's skips pass over (by the line of code that skips them),
// the chunk tags looked for, and the text tables' keys. krolrun writes them out (survey-*.txt) beside loadcheck.txt.
#pragma once

#ifdef KROL_TEST_TOOLS

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <source_location>
#include <string>
#include <utility>

namespace krol::testhooks {

struct Survey {
    bool on = std::getenv("KROL_SURVEY") != nullptr;
    bool asking = true;  // (off while the test tool itself reads, so that only the engine's own asks count)
    std::map<std::string, size_t> asked;      // "kind name" (lower case) -> times
    std::map<std::string, size_t> fields;     // a text taken from a field (lower case) -> times
    struct Skip {
        size_t times = 0, bytes = 0, nonzero = 0, timesNonzero = 0;
        std::map<std::string, size_t> nonzeroByContext;
        std::map<std::string, size_t> patterns;  // (the bytes passed over, in hex, up to 12 different ones) -> times
        size_t otherPatterns = 0;                // (times the bytes were none of those)
    };
    std::map<std::string, Skip> skips;        // "file:line" -> what its skips passed over
    std::map<std::string, size_t> tagsAsked;  // chunk tags looked for
    std::string context;                      // the record type being read ("" outside loadRecord)
    std::map<std::string, std::string> textKeys;  // text key -> "file kept" or "file shadowed"
    struct NameField {
        size_t times = 0, filled = 0;
        std::set<std::string> samples;  // (up to a few of the texts it held)
    };
    std::map<std::string, NameField> namesAt;  // "file:line" of a name field's reading -> what it held
    struct ValueField {
        size_t times = 0, nonzero = 0;
        std::set<uint32_t> samples;  // (up to a few of the values it held)
    };
    std::map<std::string, ValueField> valuesAt;  // "file:line" of a number's reading -> what it held
};

inline Survey& survey() {
    static Survey s;
    return s;
}

inline std::string lowerCopy(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

inline void asked(const char* kind, const std::string& name) {
    Survey& s = survey();
    if (s.on && s.asking && !name.empty()) ++s.asked[std::string(kind) + " " + lowerCopy(name)];
}

inline void field(const std::string& text) {
    Survey& s = survey();
    if (s.on && !text.empty()) ++s.fields[lowerCopy(text)];
}

inline void skipped(const uint8_t* p, size_t n, const std::source_location& at) {
    Survey& s = survey();
    if (!s.on) return;
    std::string file = at.file_name();
    const size_t slash = file.find_last_of("/\\");
    if (slash != std::string::npos) file = file.substr(slash + 1);
    Survey::Skip& k = s.skips[file + ":" + std::to_string(at.line())];
    ++k.times;
    k.bytes += n;
    size_t nz = 0;
    for (size_t i = 0; i < n; ++i) nz += p[i] != 0;
    k.nonzero += nz;
    static const char* const kHex = "0123456789abcdef";
    std::string hex;
    for (size_t i = 0; i < n && i < 96; ++i) {
        hex += kHex[p[i] >> 4];
        hex += kHex[p[i] & 15];
    }
    if (n > 96) hex += "+";
    auto found = k.patterns.find(hex);
    if (found != k.patterns.end()) ++found->second;
    else if (k.patterns.size() < 12) k.patterns[hex] = 1;
    else ++k.otherPatterns;
    if (nz) {
        ++k.timesNonzero;
        ++k.nonzeroByContext[s.context.empty() ? "-" : s.context];
    }
}

inline void nameAt(const std::string& text, const std::source_location& at) {
    Survey& s = survey();
    if (!s.on) return;
    std::string file = at.file_name();
    const size_t slash = file.find_last_of("/\\");
    if (slash != std::string::npos) file = file.substr(slash + 1);
    Survey::NameField& f = s.namesAt[file + ":" + std::to_string(at.line())];
    ++f.times;
    if (!text.empty()) {
        ++f.filled;
        if (f.samples.size() < 4) f.samples.insert(text);
    }
}

inline void value(uint32_t v, const std::source_location& at) {
    Survey& s = survey();
    if (!s.on) return;
    // (Keyed by the line's file and number, without the path: the file name is cut once per line kept.)
    static thread_local std::map<std::pair<const char*, uint32_t>, Survey::ValueField*> byPlace;
    Survey::ValueField*& f = byPlace[{at.file_name(), at.line()}];
    if (!f) {
        std::string file = at.file_name();
        const size_t slash = file.find_last_of("/\\");
        if (slash != std::string::npos) file = file.substr(slash + 1);
        f = &s.valuesAt[file + ":" + std::to_string(at.line())];
    }
    ++f->times;
    if (v) {
        ++f->nonzero;
        if (f->samples.size() < 6) f->samples.insert(v);
    }
}

inline void tag(const std::string& t) {
    Survey& s = survey();
    if (s.on) ++s.tagsAsked[t];
}

// The letters drawn as text into any picture since the count was last set to 0 (Fonts::draw and Typefaces::draw add
// each character that is not a space; tools/smoke_floor.py reads it through krolrun's and krollua's "glyphs").
inline uint64_t& glyphsDrawn() {
    static uint64_t n = 0;
    return n;
}

// For each sound name a sound record has begun, whether that record had words to show with it (its own caption
// field, not the name); tools/smoke_floor.py reads it through krolrun's "smoke words".
inline std::map<std::string, bool>& soundWords() {
    static std::map<std::string, bool> m;
    return m;
}

inline void glyphs(const std::string& text) {
    for (char c : text) {
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') ++glyphsDrawn();
    }
}

// A fallback hit: the engine met a form it does not handle (an argument form, an unknown kind, a lookup that missed, a
// stand-in) and went on with a default. Each is named (lower-case, dotted) and given a detail (the value met). With
// KROL_FALLBACKS set to a file, the first hit of each name and detail is added to it as one line,
// "name<TAB>detail<TAB>where<TAB>tool", where "where" is fallbackWhere() (the scene in play, as the engine last set it).
// tools/smoke_floor.py fails a title on any line. Without KROL_FALLBACKS nothing is kept.
inline std::string& fallbackWhere() {
    static std::string w;
    return w;
}

inline std::map<std::string, size_t>& fallbacksHit() {
    static std::map<std::string, size_t> m;
    return m;
}

inline void fallback(const std::string& name, const std::string& detail) {
    static const char* const file = std::getenv("KROL_FALLBACKS");
    if (!file || !*file) return;
    std::string clean = detail;
    for (char& c : clean) {
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    }
    if (clean.size() > 200) clean = clean.substr(0, 200) + "...";
    size_t& times = fallbacksHit()[name + "\t" + clean];
    if (times++ != 0) return;
    // (At most 50 different details for one name, so a fallback hit each frame with a changing value stays short.)
    static std::map<std::string, size_t> perName;
    if (++perName[name] > 50) return;
    static const char* const tool = std::getenv("KROL_FALLBACK_TOOL");
    if (FILE* f = std::fopen(file, "ab")) {
        std::fprintf(f, "%s\t%s\t%s\t%s\n", name.c_str(), clean.c_str(), fallbackWhere().c_str(), tool ? tool : "");
        std::fclose(f);
    }
}

// A line the engine logs that says it went on without doing what was asked is a fallback hit too: the line is matched
// against the forms below (first match wins) and reported under the form's name with the whole line as its detail.
// Lines that say the original does the same are settled defaults and stay quiet.
inline void logLine(const std::string& line) {
    static const char* const quiet[] = {
        "as in the original", "the original program ends here", "the original program warns here", "(a stub",
        "phone: no such number", "the original drops it too", "cannot be opened now", "not built: a flag not declared was set", "the test aid stopped",
    };
    for (const char* q : quiet) {
        if (line.find(q) != std::string::npos) return;
    }
    // (Lines that give the game's own words, a caption or a reply offered, are its text, not the engine's.)
    if (line.rfind("choice ", 0) == 0 || line.rfind("caption: ", 0) == 0) return;
    static const std::pair<const char*, const char*> forms[] = {
        {"reply logic stopped early", "engine.reply_logic_stopped"},
        {" stopped: ", "engine.script_stopped"},
        {"stopped decoding", "engine.unreadable"},
        {"not run yet", "engine.not_run_yet"},
        {"unsupported puzzle", "engine.puzzle_unbuilt"},
        {"not built", "engine.not_built"},
        {"not shown yet", "engine.not_built"},
        {"none this engine can show", "engine.not_built"},
        {"of a later scripted kind", "engine.not_built"},
        {"no summary this engine understands", "engine.unknown_form"},
        {"is not done", "engine.action_not_done"},
        {"not done yet", "engine.action_not_done"},
        {"is not handled", "engine.action_not_done"},
        {"is not a command", "engine.unknown_form"},
        {"unknown mode", "engine.unknown_form"},
        {"which is not running", "engine.stream_not_running"},
        {"a film not running", "engine.stream_not_running"},
        {"cannot be ended", "engine.stream_not_running"},
        {"not in the package", "engine.data_missing"},
        {"the game data has no", "engine.data_missing"},
        {"has no film named", "engine.data_missing"},
        {"no file named", "engine.data_missing"},
        {"no sound named", "engine.data_missing"},
        {"no movie named", "engine.data_missing"},
        {"no animation sheet named", "engine.data_missing"},
        {"no reply file named", "engine.data_missing"},
        {"no script for scene", "engine.data_missing"},
        {"no character named", "engine.data_missing"},
        {"carries no hint tables", "engine.data_missing"},
        {"no commands were left", "engine.data_missing"},
        {"is missing", "engine.data_missing"},
        {"has nothing to play", "engine.data_missing"},
        {"could not", "engine.unreadable"},
        {"cannot be", "engine.unreadable"},
        {"cannot follow", "engine.unreadable"},
        {"cannot take", "engine.unreadable"},
    };
    for (const auto& [pattern, name] : forms) {
        if (line.find(pattern) != std::string::npos) {
            fallback(name, line);
            return;
        }
    }
}

}  // namespace krol::testhooks

#endif
