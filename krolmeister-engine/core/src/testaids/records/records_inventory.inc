// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_inventory.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

// (For planning) A collection's name and an item as the facts write them: the name's spaces as "_", the item as the hex
// of its bytes, so that each stays one word.
static std::string factWord(const std::string& name) {
    std::string out = name;
    std::replace(out.begin(), out.end(), ' ', '_');
    return out;
}
static std::string factHex(const std::string& item) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (unsigned char c : item) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

void ItemChange::facts(std::vector<Fact>& out) const {
    if (take_) {
        out.push_back({'i', item_, 0, ""});  // (whichever character: see below)
        return;
    }
    // (For planning: the named form gives the character it goes to as "to:" and the name, its spaces as "_"; the
    // others, whichever character: the planner keeps one inventory for all.)
    std::string to = characterName_;
    std::replace(to.begin(), to.end(), ' ', '_');
    out.push_back({'i', item_, 1, form_ == kNamed && !to.empty() ? "to:" + to : ""});
}

// (For planning: each item added, "C0=1[add:NAME:ITEM]".)
void CollectionEdit::facts(std::vector<Fact>& out) const {
    for (const std::string& item : items_.items) out.push_back({'C', 0, 1, "add:" + factWord(name_) + ":" + factHex(item)});
}

void CollectionCheck::facts(std::vector<Fact>& out) const {
    // (For planning: the first flag of a test of items under what it tests, "[coll:NAME:TYPE:ITEM,ITEM...]".)
    for (size_t i = 0; i < flags_.size(); ++i) {
        if (flags_[i].label == kNoFlag) continue;
        std::string when;
        if (i == 0 && type_ != 2) {
            when = "coll:" + factWord(name_) + ":" + std::to_string(type_) + ":";
            for (size_t k = 0; k < items_.items.size(); ++k) when += (k ? "," : "") + factHex(items_.items[k]);
        }
        out.push_back({'f', flags_[i].label, flags_[i].value, when});
    }
}

void AddItemShort::facts(std::vector<Fact>& out) const { out.push_back({'i', item_, 1, ""}); }

void ResourceUse::places(std::vector<Place>& out) const {
    if (!area_.empty()) out.push_back({-1, area_, cursor});
}

void ResourceUse::facts(std::vector<Fact>& out) const {
    // (What it brings about, it brings about only if the amount is there to take: "r", the resource and
    // the least there must be. What it pays or takes is a fact of its own.)
    // (Where the record names a character, it is that character's own purse, whoever is played: written as the
    // resource plus a hundred for each place of the character in the list, counting from one.)
    const int purse = character_ == Engine::kPlayingCharacter ? resource_ : resource_ + 100 * (int(character_) + 1);
    const std::string when = mode_ == kAdd && amount_ < 0 ? "r" + std::to_string(purse) + "=" + std::to_string(-int(amount_)) : std::string();
    if (flag_.label >= 0) out.push_back({'f', flag_.label, flag_.value, when});
    if (next_.scene != kNoScene) out.push_back({'s', next_.scene, 1, when});
    if (mode_ == kAdd && amount_ != 0 && character_ == Engine::kPlayingCharacter) out.push_back({'r', resource_, amount_, ""});
}

void ViewItem::facts(std::vector<Fact>& out) const {
    if (gives_) out.push_back({'i', item_, 1, ""});
}

// The item's close-up ("c" and the item): the game's description turns it into the close-up's scene, where the
// item is one that is only looked at and has one (see Engine::describeGame). The value is the record's keep word:
// with it, the item kept as viewed comes back into the inventory once the close-up is left.
void ViewItemCloseUp::facts(std::vector<Fact>& out) const {
    if (item_ >= 0) out.push_back({'c', item_, keeps_ ? 1 : 0, ""});
}

}  // namespace
}  // namespace krol::game
