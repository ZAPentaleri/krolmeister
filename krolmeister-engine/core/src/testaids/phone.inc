// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/phone.cpp, for the test tools only (see KROL_ENGINE_QUERY in chunk/engine.h): included at
// that file's end, in a build with the aids.

#include "point_names.h"

namespace krol::game {

bool Phone::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (cameraPhone_ && testPointCameraPhone(name, x, y)) return true;
    auto middle = [&](const Rect& r) { return detail::middlePoint(r, x, y); };
    if (name == "phone:close") return middle(closePlace_);
    if (name == "phone:call") return middle(buttons_[kCall].place);
    if (name == "phone:web") return middle(buttons_[kWeb].place);
    if (name == "phone:directory") return middle(buttons_[kDirectory].place);
    if (name == "phone:help") return middle(helpButton_.place);
    // On the web side: the menu's two buttons, search, back and home, and the first line of a list.
    if (name == "phone:mail") return mode_ == Mode::Online && middle(mailButton_.place);
    if (name == "phone:browser") return mode_ == Mode::Online && middle(browserButton_.place);
    if (name == "phone:search") return mode_ == Mode::Browser && middle(searchButton_.place);
    if (name == "phone:back") return middle(mode_ == Mode::Online || mode_ == Mode::Directory || mode_ == Mode::Help ? back_.place : bigBack_.place);
    if (name == "phone:home") return mode_ == Mode::Search && middle(bigHome_.place);
    // (The small screen's own up and down, where it has them: the directory and help.)
    const bool small = (mode_ == Mode::Directory || mode_ == Mode::Help) && !listUp_.place.empty();
    if (name == "phone:down") return middle(small ? listDown_.place : scrollDown_.place);
    if (name == "phone:up") return middle(small ? listUp_.place : scrollUp_.place);
    if (name == "phone:first") {
        x = bigArea_.left + bigArea_.width() / 2;
        y = bigArea_.top + kPageMargin + 4;
        return mode_ == Mode::Search || mode_ == Mode::MailList;
    }
    if (name.rfind("phone:key:", 0) != 0) return false;
    const std::string which = name.substr(10);
    if (which == "star") return middle(keys_[kStarKey].place);
    if (which == "hash") return middle(keys_[kHashKey].place);
    if (which.size() != 1 || which[0] < '0' || which[0] > '9') return false;
    return middle(keys_[which[0] == '0' ? kZeroKey : size_t(which[0] - '1')].place);
}

// The mode the phone is in, by name.
std::string Phone::modeName() const {
    static const char* const names[] = {"home", "dialing", "ringing", "no-answer", "directory", "online", "browser",
                                        "search", "page", "mail", "message", "camera", "pictures", "delete-ask",
                                        "notice", "help"};
    return names[size_t(mode_)];
}

}  // namespace krol::game
