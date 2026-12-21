// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── the phone book ───────────────────────────────────────────────────────

// (The book is kept among the texts kept with the saved game: fields apart by 0x1f, entries by 0x1e.)
std::vector<Engine::PhoneBookLine> Engine::phoneBook() const {
    std::vector<PhoneBookLine> book;
    const auto kept = keptText_.find("phone book");
    if (kept == keptText_.end()) return book;
    std::stringstream in(kept->second);
    for (std::string entry; std::getline(in, entry, '\x1e');) {
        std::vector<std::string> parts;
        std::stringstream fields(entry);
        for (std::string part; std::getline(fields, part, '\x1f');) parts.push_back(part);
        if (parts.size() < 4) continue;
        book.push_back({parts[0], parts[1], parts[2], uint16_t(std::atoi(parts[3].c_str()))});
    }
    return book;
}

void Engine::addPhoneEntry(const PhoneBookLine& entry) {
    std::vector<PhoneBookLine> book = phoneBook();
    const bool known = std::any_of(book.begin(), book.end(), [&](const PhoneBookLine& e) { return e.contact == entry.contact; });
    if (!known) {
        book.push_back(entry);
        std::string out;
        for (const PhoneBookLine& e : book) out += e.contact + '\x1f' + e.number + '\x1f' + e.scene + '\x1f' + std::to_string(e.flag) + '\x1e';
        keptText_["phone book"] = out;
    }
    showPhoneBook();
}

void Engine::showPhoneBook() {
    for (const PhoneBookLine& e : phoneBook()) {
        const std::string name = "PB:" + e.contact;
        if (!panels_.control(name) && !panels_.create(name, "PhoneBookEntry", "CellPhoneDialog")) {
            log("the phone's line for " + e.contact + " could not be made");
            continue;
        }
        panels_.setText(name, e.flag != 0xFFFF && !flag(int16_t(e.flag), 1) ? e.number : e.contact);
    }
}

}  // namespace krol::game
