// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_game.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

// (For planning: the phone brought up with a call already put through leads to the call's scene.)
void ControlInterface::facts(std::vector<Fact>& out) const {
    if (icon_ == kPhoneIcon && command_ == 1 && first_ != kNoScene) out.push_back({'s', first_, 1, ""});
}

// (For planning: a panel or control shown or enabled, "U1=1[ui:NAME]", or hidden or disabled, "U9=0[ui:NAME]".)
void PanelCommand::facts(std::vector<Fact>& out) const {
    if (command_ != 1 && command_ != 2 && command_ != 8 && command_ != 9) return;
    std::string name = victim_;
    std::replace(name.begin(), name.end(), ' ', '_');
    out.push_back({'U', int32_t(command_), command_ == 1 || command_ == 8 ? 1 : 0, "ui:" + name});
}

// (For planning: the character's own flag is set, the others' cleared.)
void PlayCharacter::facts(std::vector<Fact>& out) const {
    for (size_t i = 0; i < flags_.size(); ++i) {
        if (flags_[i] != 0) out.push_back({'f', flags_[i], uint8_t(i == character_ ? 1 : 0), ""});
    }
}

void GameOver::facts(std::vector<Fact>& out) const {
    if (won_) out.push_back({'w', 0, 1, ""});
}

}  // namespace
}  // namespace krol::game
