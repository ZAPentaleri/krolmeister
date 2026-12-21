// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/camera_phone.cpp, for the test tools only (see KROL_ENGINE_QUERY in chunk/engine.h):
// included at that file's end, in a build with the aids.

#include "point_names.h"

namespace krol::game {

bool Phone::testPointCameraPhone(const std::string& name, int32_t& x, int32_t& y) const {
    auto middle = [&](const Rect& r) { return detail::middlePoint(r, x, y); };
    // "phone:soft:N": the key under the screen, left (0), middle (1) or right (2).
    if (int asked = 0; detail::numberAfter(name, "phone:soft:", asked)) {
        const size_t i = size_t(asked);
        return i < kSoftKeys && middle(buttons_[i].place);
    }
    if (name == "phone:back") return middle(big() ? bigBack_.place : smallBack_.place);
    if (name == "phone:pictures") return mode_ == Mode::Online && middle(viewPictures_.place);
    if (name == "phone:mail") return mode_ == Mode::Online && middle(mailButton_.place);
    if (name == "phone:browser") return mode_ == Mode::Online && middle(browserButton_.place);
    if (name == "phone:screen") return middle(lcd_);
    // "phone:row:N": row N of the directory showing; "phone:contact:N": the row of entry N of the table.
    if (int asked = 0; detail::numberAfter(name, "phone:row:", asked)) {
        const size_t row = size_t(asked);
        return mode_ == Mode::Directory && row < rowsShown_.size() && middle(rowsShown_[row].second);
    }
    if (int asked = 0; detail::numberAfter(name, "phone:contact:", asked)) {
        const size_t entry = size_t(asked);
        for (const auto& [shown, place] : rowsShown_) {
            if (shown == entry && mode_ == Mode::Directory) return middle(place);
        }
        return false;
    }
    // "phone:earlier", "phone:later": the arrows to the picture before or after the one showing.
    if (name == "phone:earlier") return mode_ == Mode::Pictures && shownPicture_ > 0 && middle(listUp_.place);
    if (name == "phone:later") return mode_ == Mode::Pictures && shownPicture_ + 1 < pictures_.size() && middle(listDown_.place);
    // "phone:subject:N": in the camera, where the pointer puts the viewfinder's middle on marked subject N.
    if (int asked = 0; detail::numberAfter(name, "phone:subject:", asked)) {
        const size_t i = size_t(asked);
        if (mode_ != Mode::Camera || i >= subjects_.size()) return false;
        return middle(subjects_[i].area.moved(viewport_.left, viewport_.top));
    }
    return false;
}

}  // namespace krol::game
