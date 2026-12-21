// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_text.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void CreditsScroll::facts(std::vector<Fact>& out) const {
    if (!stays() && won_) out.push_back({'w', 0, 1, ""});
    // (A text held in place never goes through, so its flag is never set by it: game 17's pages name the flag their
    // own leaving sets.)
    if (!stays() && flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

void TypewriterText::facts(std::vector<Fact>& out) const {
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

}  // namespace
}  // namespace krol::game
