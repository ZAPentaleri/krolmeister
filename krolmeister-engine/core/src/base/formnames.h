// Part of the Krolmeister Project (2019-2026).
// The value names of a form layout's type, as a feature table's FORM_TYPE row lists them ("a, b, c"; see
// src/chunk/features.def and src/lua/features.def), and a test of a value against a set of named values.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <string_view>

#include "bytes.h"

namespace krol {

// The place (1 for the first) of `name` in the list `names` ("a, b, c"); 0 when the list lacks it.
inline int formValueIndex(std::string_view names, std::string_view name) {
    int index = 1;
    size_t at = 0;
    while (at <= names.size()) {
        size_t end = names.find(',', at);
        if (end == std::string_view::npos) end = names.size();
        std::string_view item = names.substr(at, end - at);
        while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
        while (!item.empty() && item.back() == ' ') item.remove_suffix(1);
        if (!item.empty() && item == name) return index;
        ++index;
        at = end + 1;
    }
    return 0;
}

// The name at place `index` (1 for the first) of the list `names`; "none" for 0 or a place past the list's end.
inline std::string formValueName(std::string_view names, int index) {
    int place = 1;
    size_t at = 0;
    while (index > 0 && at <= names.size()) {
        size_t end = names.find(',', at);
        if (end == std::string_view::npos) end = names.size();
        if (place == index) {
            std::string_view item = names.substr(at, end - at);
            while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
            while (!item.empty() && item.back() == ' ') item.remove_suffix(1);
            return std::string(item);
        }
        ++place;
        at = end + 1;
    }
    return "none";
}

// A layout's value from the package's text for it: for a form layout (`names` its type's value names), the place of
// the value's name in the list; for a layout that is a number (`names` null), the number (0 for no text). Anything
// else is an error.
inline int layoutFromText(const char* names, const std::string& layout, const std::string& text) {
    if (names) {
        const int index = formValueIndex(names, text);
        if (index == 0) throw Error("The package names a form this engine does not know for the layout " + layout + ": " + text);
        return index;
    }
    if (text.empty()) return 0;
    char* end = nullptr;
    const long number = std::strtol(text.c_str(), &end, 10);
    if (*end != '\0') throw Error("The package gives the layout " + layout + " a value that is not a number: " + text);
    return int(number);
}

// Whether `value` is one of `set`.
template <class T>
constexpr bool isAnyOf(T value, std::initializer_list<T> set) {
    for (const T& each : set) {
        if (value == each) return true;
    }
    return false;
}

}  // namespace krol
