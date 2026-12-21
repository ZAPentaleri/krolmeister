// Part of the Krolmeister Project (2019-2026).
// The features of a Lua game: each is one behavior a game has or lacks, asked by name (LuaGame::has(Feature::name) in
// the engine, krol.feature.name in the prelude), never by the game's number.
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../base/formnames.h"

namespace krol::lua {

enum class Feature : uint16_t {
#define FEATURE(name) name,
#define LAYOUT(name)
#define FORM(name, type)
#define FORM_TYPE(type, ...)
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE
    count
};

// The layout selectors: each names the form of something a game reads or follows, by a number or (a FORM row) by
// one of its form type's values.
enum class Layout : uint16_t {
#define FEATURE(name)
#define LAYOUT(name) name,
#define FORM(name, type) name,
#define FORM_TYPE(type, ...)
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE
    count
};

// The form types, each a FORM_TYPE row's values in its order after none (the layout not listed).
#define FEATURE(name)
#define LAYOUT(name)
#define FORM(name, type)
#define FORM_TYPE(type, ...) enum class type : uint8_t { none, __VA_ARGS__ };
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE

// The features one game has.
class Features {
public:
    // The set a package's list of feature names and its layouts (each given as its text: a number, or a form's value
    // name) give; a name not known here is an error. A package that lists none has none.
    static Features fromNames(const std::vector<std::string>& names, const std::vector<std::pair<std::string, std::string>>& layouts);
    bool has(Feature f) const { return bits_[size_t(f)]; }
    int layout(Layout l) const { return layouts_[size_t(l)]; }
    // A form layout's value, of its form type F.
    template <class F>
    F form(Layout l) const { return F(layouts_[size_t(l)]); }
    // A form layout's value names ("a, b, c"), or null for a layout that is a number.
    static const char* valueNames(Layout l);
    // The feature's and the layout's names, as the table and a package's lists write them.
    static const char* name(Feature f);
    static const char* name(Layout l);

private:
    std::bitset<size_t(Feature::count)> bits_;
    std::array<int, size_t(Layout::count)> layouts_{};
};

}  // namespace krol::lua
