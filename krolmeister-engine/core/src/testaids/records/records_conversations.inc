// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_conversations.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void Conversation::facts(std::vector<Fact>& out) const {
    // (The scene the conversation goes on to is taken only when no reply is picked. In the later form, which
    // has replies of its own and a character's replies and goodbye besides, that is when none is shown: it is
    // not given as a way out of a conversation that has any.)
    const bool anyReplies = !replies_.empty() || extraReplies_ < kCharacters || goodbye_ < kCharacters ||
                            !replyFile_.empty() || !goodbyeFile_.empty();
    if (hasNextScene_ && next_.scene != kNoScene && !(wordsFromTable_ && anyReplies)) out.push_back({'s', next_.scene, 1, ""});
    if (namedReplyFiles_) {
        if (!replyFile_.empty()) out.push_back({'p', 0, 1, replyFile_});
        if (!goodbyeFile_.empty()) out.push_back({'g', 0, 1, goodbyeFile_});
    } else {
        out.push_back({'p', extraReplies_, 1, ""});
        out.push_back({'g', goodbye_, 1, ""});
    }
    for (const Reply& r : replies_) {
        if (r.scene != kNoScene) out.push_back({'s', r.scene, 1, r.conditions.asText()});
    }
    for (const Effect& f : effects_) {
        if (f.kind == 1) out.push_back({'f', f.flag.label, f.flag.value, f.conditions.asText()});
        else if (f.kind == 2) out.push_back({'i', f.flag.label, f.flag.value, f.conditions.asText()});
    }
}

std::vector<uint16_t> Conversation::choiceScenes() const {
    std::vector<uint16_t> out;
    for (size_t i : shown_) out.push_back(replies_[i].scene);
    return out;
}

void BranchingConversation::facts(std::vector<Fact>& out) const {
    // (A reply or branch offered only under its own conditions says them: two neighbors both marked are either one,
    // as holds() takes them; an item is wanted carried as holds() tests it.)
    const auto text = [&](const std::vector<Condition>& all) {
        std::string s;
        for (size_t i = 0; i < all.size(); ++i) {
            const Condition& c = all[i];
            if (c.kind != 1 && c.kind != 2) continue;
            const bool carried = stateRulesStrictCels_ || stateRules_ ? c.value == 1 : twoMeansSet_ ? c.value == 2 : c.value != 0;
            if (!s.empty()) s += i > 0 && all[i - 1].orMark && c.orMark ? "|" : "&";
            s += c.kind == 2 ? "i" + std::to_string(c.label) + "=" + (carried ? "1" : "0") : "f" + std::to_string(c.label) + "=" + std::to_string(int(c.value));
        }
        return s;
    };
    for (const Reply& r : replies_) {
        if (r.change.scene != kNoScene) out.push_back({'s', r.change.scene, 1, text(r.conditions)});
    }
    for (const Branch& b : branches_) {
        if (b.change.scene != kNoScene) out.push_back({'s', b.change.scene, 1, text(b.conditions)});
    }
    if (defaultNext_ && next_.scene != kNoScene) out.push_back({'s', next_.scene, 1, ""});
    // (A line with no replies at all that ends by going back to the scene kept: that way back, taken when no branch
    // holds.)
    if (popNext_ && !defaultNext_ && replies_.empty() && replyCharacter_ == kNone && goodbyeCharacter_ == kNone) out.push_back({'b', 0, 1, ""});
    out.push_back({'p', replyCharacter_, 1, ""});
    out.push_back({'g', goodbyeCharacter_, 1, ""});
    for (const FlagEffect& f : flags_) {
        if (f.kind == 1 && f.flag.label != kNoFlag) out.push_back({'f', f.flag.label, f.flag.value, ""});
    }
}

std::vector<uint16_t> BranchingConversation::choiceScenes() const {
    std::vector<uint16_t> out;
    for (const Reply& r : shown_) out.push_back(r.change.scene);
    return out;
}

}  // namespace
}  // namespace krol::game

namespace krol::game {
namespace {

std::string Conditions::asText() const {
    std::string out;
    for (size_t i = 0; i < all.size(); ++i) {
        // (An item is wanted carried for any value but 0, as Conditions::one tests it.)
        const int value = all[i].kind == 2 ? (all[i].flag.value != 0 ? 1 : 0) : int(all[i].flag.value);
        out += (all[i].kind == 2 ? "i" : "f") + std::to_string(all[i].flag.label) + "=" + std::to_string(value);
        if (i + 1 < all.size()) out += all[i].orNext ? "|" : "&";
    }
    return out;
}

}  // namespace
}  // namespace krol::game
