// Part of the Krolmeister Project (2019-2026).
// The terms of a feature table's rows (see featureterms.h).
#include "featureterms.h"

#include <algorithm>
#include <cstdlib>

#include "bytes.h"

namespace krol {

namespace {

// One term: every atom joined by "+" holds.
bool termHolds(const std::string& term, const std::function<bool(const std::string&)>& atom) {
    bool all = true;
    size_t from = 0;
    while (from <= term.size()) {
        const size_t plus = std::min(term.find('+', from), term.size());
        const std::string a = term.substr(from, plus - from);
        if (a.empty() || a == "!") throw Error("feature table: an empty atom in the term " + term);
        const bool negated = a[0] == '!';
        if (atom(negated ? a.substr(1) : a) == negated) all = false;
        from = plus + 1;
    }
    return all;
}

}  // namespace

bool termsHold(const char* games, const std::function<bool(const std::string&)>& atom) {
    const std::string text = games;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string term = text.substr(at, end - at);
        at = end + 1;
        if (!term.empty() && termHolds(term, atom)) return true;
    }
    return false;
}

int layoutValue(const char* entries, const std::function<bool(const std::string&)>& atom) {
    const std::string text = entries;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string entry = text.substr(at, end - at);
        at = end + 1;
        if (entry.empty()) continue;
        const size_t equals = entry.find('=');
        if (equals == std::string::npos) throw Error("feature table: a layout entry not understood: " + entry);
        if (termHolds(entry.substr(0, equals), atom)) return std::atoi(entry.c_str() + equals + 1);
    }
    return 0;
}

}  // namespace krol
