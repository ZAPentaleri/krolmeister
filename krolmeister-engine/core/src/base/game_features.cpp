// Part of the Krolmeister Project (2019-2026).

#include "game_features.h"

#include <map>
#include <mutex>
#include <set>

#include "bytes.h"

namespace krol {

extern const char kGameFeaturesTable[];

const char* builtInGameFeatures() { return kGameFeaturesTable; }

namespace {

struct Switches {
    std::set<std::string> features;
    std::map<std::string, Json> layouts;
};

std::string titleText(const Json& value) {
    return value.type == Json::Type::Number ? std::to_string(value.integer()) : value.str();
}

// The steps of the built-in table, then the overlay's, in order; only the switches of the titles the asked title is
// built from are worked out.
class Chain {
public:
    Chain(const Json& table, const Json& overlay) {
        for (const Json* t : {&table, &overlay}) {
            for (const Json& step : (*t)["titles"].array) steps_.push_back(&step);
        }
    }

    // The switches `title` has before step `end` (all of them: steps_.size()); none for a title no earlier step names.
    Switches before(const std::string& title, size_t end) {
        size_t i = end;
        while (i > 0 && titleText((*steps_[i - 1])["title"]) != title) --i;
        if (i == 0) return {};
        const Json& step = *steps_[i - 1];
        Switches next;
        if (!step["from"].isNull()) {
            const std::string from = titleText(step["from"]);
            if (!named(from, i - 1)) {
                throw Error("The game feature table's title " + title + " builds on " + from + ", which is not listed before it.");
            }
            next = before(from, i - 1);
        } else {
            next = before(title, i - 1);
        }
        for (const Json& n : step["add"].array) next.features.insert(n.str());
        for (const Json& n : step["drop"].array) next.features.erase(n.str());
        for (const auto& [name, value] : step["layouts"].object) next.layouts[name] = value;
        return next;
    }

    size_t size() const { return steps_.size(); }

private:
    bool named(const std::string& title, size_t end) const {
        for (size_t i = 0; i < end; ++i) {
            if (titleText((*steps_[i])["title"]) == title) return true;
        }
        return false;
    }

    std::vector<const Json*> steps_;
};

// A value written as text in one way only, so that two equal overlays give the same key.
void writeKey(const Json& value, std::string& out) {
    switch (value.type) {
        case Json::Type::Null: out += 'n'; break;
        case Json::Type::Bool: out += value.boolean ? 't' : 'f'; break;
        case Json::Type::Number: out += 'd' + std::to_string(value.number) + ';'; break;
        case Json::Type::String: out += 's' + std::to_string(value.string.size()) + ':' + value.string; break;
        case Json::Type::Array:
            out += '[';
            for (const Json& v : value.array) writeKey(v, out);
            out += ']';
            break;
        case Json::Type::Object:
            out += '{';
            for (const auto& [k, v] : value.object) {
                out += std::to_string(k.size()) + ':' + k;
                writeKey(v, out);
            }
            out += '}';
            break;
    }
}

}  // namespace

GameSwitches resolveGameSwitches(const Json& table, const Json& overlay, const std::string& title) {
    Chain chain(table, overlay);
    const Switches found = chain.before(title, chain.size());
    GameSwitches out;
    out.features.assign(found.features.begin(), found.features.end());
    for (const auto& [name, value] : found.layouts) {
        if (value.type == Json::Type::Number && value.integer() != 0) {
            out.layouts.emplace_back(name, std::to_string(int(value.integer())));
        } else if (value.type == Json::Type::String && !value.string.empty()) {
            out.layouts.emplace_back(name, value.string);
        }
    }
    return out;
}

// The built-in table is parsed only when a game's switches are not yet known, and not kept: what is kept is each
// game's switches, by its title and its package's own table, so a game opened again (or asked again while it opens)
// is not worked out twice.
GameSwitches gameSwitches(const Json& manifest) {
    const std::string title = titleText(manifest["game"]["canonical"]);
    if (title.empty()) return {};
    std::string key = title + '\n';
    writeKey(manifest["game_features"], key);
    static std::mutex guard;
    static std::map<std::string, GameSwitches> known;
    std::lock_guard<std::mutex> lock(guard);
    if (const auto found = known.find(key); found != known.end()) return found->second;
    GameSwitches resolved = resolveGameSwitches(Json::parse(builtInGameFeatures()), manifest["game_features"], title);
    known.emplace(std::move(key), resolved);
    return resolved;
}

}  // namespace krol
