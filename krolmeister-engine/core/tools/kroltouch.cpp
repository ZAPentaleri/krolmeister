// Part of the Krolmeister Project (2019-2026).

// Command-line check of the touch-to-pointer translation: runs scripts of touches and checks the pointer.
//
//   kroltouch <script>...

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

#include "input/touch.h"

// Runs a script of touches through the touch-to-pointer translation and checks what comes out.
//
//   content SL ST SR SB  GL GT GR GB   a screen area showing game content, and the game pixels it stands for
//   pad L T R B | left L T R B | right L T R B    the steering pad and the two mouse-button areas
//   mode trackpad|absolute|stick
//   speed TRACKPAD STICK     trackpad speed and stick top speed
//   hold L T R B | hold off  the pointer held to a part of the picture (game pixels, edges included), or let go
//   down ID X Y T | move ID X Y T | up ID X Y T | cancel ID X Y T    a finger, in screen pixels, at time T (ms)
//   tick T                   a frame at time T
//   expect X Y BUTTONS       the pointer (game pixels) and buttons now; * for "any"
//   expect used 0|1          whether the pointer has been used since the last such line
int runTouchScript(const char* path) {
    std::ifstream script(path);
    if (!script) {
        std::fprintf(stderr, "error: the touch script could not be opened\n");
        return 2;
    }
    krol::input::TouchPointer pointer;
    std::vector<krol::input::ContentArea> content;
    krol::input::Box pad, left, right;
    krol::input::TouchSettings settings;
    int failures = 0, lineNumber = 0;
    std::string line;
    auto box = [](std::istringstream& in) {
        krol::input::Box b;
        in >> b.left >> b.top >> b.right >> b.bottom;
        return b;
    };
    while (std::getline(script, line)) {
        ++lineNumber;
        std::istringstream in(line);
        std::string command;
        in >> command;
        if (command.empty() || command[0] == '#') continue;
        if (command == "content") {
            krol::input::ContentArea a;
            a.screen = box(in);
            a.game = box(in);
            content.push_back(a);
            pointer.setLayout(content, pad, left, right);
        } else if (command == "pad" || command == "left" || command == "right") {
            (command == "pad" ? pad : command == "left" ? left : right) = box(in);
            pointer.setLayout(content, pad, left, right);
        } else if (command == "mode") {
            std::string name;
            in >> name;
            settings.mode = name == "absolute" ? krol::input::PadMode::Absolute
                          : name == "stick" ? krol::input::PadMode::Stick : krol::input::PadMode::Trackpad;
            pointer.setSettings(settings);
        } else if (command == "hold") {
            std::string first;
            in >> first;
            if (first == "off") {
                pointer.setHold(false, {}, false);
            } else {
                std::istringstream rest(first + " " + std::string(std::istreambuf_iterator<char>(in), {}));
                pointer.setHold(true, box(rest), true);
            }
        } else if (command == "speed") {
            in >> settings.trackpadSpeed >> settings.stickTopSpeed;
            pointer.setSettings(settings);
        } else if (command == "down" || command == "move" || command == "up" || command == "cancel") {
            int id = 0;
            float x = 0, y = 0;
            uint32_t t = 0;
            in >> id >> x >> y >> t;
            pointer.touch(id, command == "down" ? krol::input::TouchAction::Down : command == "move" ? krol::input::TouchAction::Move
                              : command == "up" ? krol::input::TouchAction::Up : krol::input::TouchAction::Cancel, x, y, t);
        } else if (command == "tick") {
            uint32_t t = 0;
            in >> t;
            pointer.tick(t);
        } else if (command == "expect") {
            std::string a, b, c;
            in >> a >> b >> c;
            bool ok;
            if (a == "used") {
                const bool used = pointer.takeUsed();
                ok = used == (b == "1");
                if (!ok) std::printf("line %d: FAILED: used is %d, wanted %s\n", lineNumber, int(used), b.c_str());
            } else {
                ok = (a == "*" || std::atoi(a.c_str()) == pointer.x()) && (b == "*" || std::atoi(b.c_str()) == pointer.y()) &&
                     (c == "*" || uint32_t(std::atoi(c.c_str())) == pointer.buttons());
                if (!ok) {
                    std::printf("line %d: FAILED: pointer is %d %d buttons %u, wanted %s %s %s\n", lineNumber, pointer.x(), pointer.y(),
                                pointer.buttons(), a.c_str(), b.c_str(), c.c_str());
                }
            }
            failures += ok ? 0 : 1;
        } else {
            std::printf("line %d: unknown command %s\n", lineNumber, command.c_str());
            ++failures;
        }
    }
    std::printf("%s: %s\n", path, failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: kroltouch <script>...\n");
        return 2;
    }
    int worst = 0;
    for (int i = 1; i < argc; ++i) worst = std::max(worst, runTouchScript(argv[i]));
    return worst;
}
