// Part of the Krolmeister Project (2019-2026).

#include "keyboard.h"

#include <algorithm>

#if KROL_EMULATION
#include "../chunk/engine.h"
#endif

namespace krol::input {

namespace {

void appendUtf8(std::string& out, uint32_t c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    } else {
        out += char(0xF0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3F));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
}

// The characters of some UTF-8 text, one by one (a byte that is not part of a proper sequence taken as Latin-1).
std::vector<uint32_t> characters(const std::string& text) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i]);
        const size_t extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        bool proper = extra > 0;
        for (size_t k = 1; proper && k <= extra; ++k) proper = i + k < text.size() && (uint8_t(text[i + k]) & 0xC0) == 0x80;
        if (!proper) {
            out.push_back(c);
            ++i;
            continue;
        }
        uint32_t v = c & (0x3F >> extra);
        for (size_t k = 1; k <= extra; ++k) v = (v << 6) | (uint8_t(text[i + k]) & 0x3F);
        out.push_back(v);
        i += extra + 1;
    }
    return out;
}

}  // namespace

void Keyboard::key(int code, bool down, uint32_t c) {
    if (code > 0) {
        queued_.push_back(KeyAction{KeyAction::Key, code, down, {}});
        const auto at = std::find(held_.begin(), held_.end(), code);
        if (down && at == held_.end()) held_.push_back(code);
        if (!down && at != held_.end()) held_.erase(at);
    }
    if (!down) return;
    if (code == kBackspace) c = 8;
    if (code == kEnter) c = 13;
    if (c == 8 || c == 13 || c >= 32) character(c);
}

void Keyboard::character(uint32_t c) {
    if (c == 8) {
        text("\b");
    } else if (c == 13 || c == 10) {
        text("\n");
    } else if (c >= 32 && c != 127) {
        std::string one;
        appendUtf8(one, c);
        text(one);
    }
}

void Keyboard::text(const std::string& utf8) {
    if (utf8.empty()) return;
    // (Typing that follows typing is kept as one piece.)
    if (!queued_.empty() && queued_.back().kind == KeyAction::Text) {
        queued_.back().text += utf8;
    } else {
        queued_.push_back(KeyAction{KeyAction::Text, 0, false, utf8});
    }
}

void Keyboard::releaseAll() {
    for (int code : held_) queued_.push_back(KeyAction{KeyAction::Key, code, false, {}});
    held_.clear();
}

std::vector<KeyAction> Keyboard::take() {
    std::vector<KeyAction> out;
    out.swap(queued_);
    return out;
}

#if KROL_EMULATION
bool deliver(game::Engine& engine, const std::vector<KeyAction>& actions) {
    using Key = game::Engine::Key;
    bool refused = false;
    for (const KeyAction& a : actions) {
        if (a.kind == KeyAction::Key) {
            engine.windowsKey(a.code, a.down);
            if (!a.down) continue;
            if (a.code == kLeft) engine.keyDown(Key::Left);
            else if (a.code == kRight) engine.keyDown(Key::Right);
            else if (a.code == kUp) engine.keyDown(Key::Up);
            else if (a.code == kDown) engine.keyDown(Key::Down);
            continue;
        }
        // Typed characters: what the place being typed into takes, as the game says (all, if it has not said).
        const std::string takes = engine.typingChars();
        for (uint32_t c : characters(a.text)) {
            if (c == '\b') {
                engine.key(8);
            } else if (c == '\n') {
                engine.key(13);
            } else if (c >= 32 && c <= 255 && (takes.empty() || takes.find(char(c)) != std::string::npos)) {
                engine.key(uint8_t(c));
            } else if (engine.wantsKeyboard()) {
                refused = true;
            }
        }
    }
    return refused;
}
#endif

}  // namespace krol::input
