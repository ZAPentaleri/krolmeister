// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_phone.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

// (For planning: once the entry is in the book, a call to it runs its scene from wherever the player is.)
void AddPhoneEntry::facts(std::vector<Fact>& out) const {
    const std::string& s = entry_.scene;
    if (s.size() > 1 && (s[0] == 's' || s[0] == 'S') && std::all_of(s.begin() + 1, s.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        out.push_back({'s', std::atoi(s.c_str() + 1), 1, "phone"});
    }
}

void PhonePopScene::facts(std::vector<Fact>& out) const {
    if (scene_ != kNoScene) out.push_back({'s', scene_, 1, ""});
}

}  // namespace
}  // namespace krol::game
