// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_timers.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

// (For planning: when its time comes, the alarm it sets gives its flags their values.)
// (And, in game 16, which timer it works on and how: "t<timer>=<command>", for telling a scene that warms the
// player, where the cold's timer is cleared, held or taken back, from one that chills.)
void TimerCommand::facts(std::vector<Fact>& out) const {
    if (countedAlarm_) out.push_back({'t', index_, command_, ""});
    if (command_ != kOnce && command_ != kAndOn) return;
    for (const auto& [flag, value] : alarm_.flags) {
        if (flag != kNoFlag) out.push_back({'f', flag, value, ""});
    }
}

}  // namespace
}  // namespace krol::game
