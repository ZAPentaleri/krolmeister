// Part of the Krolmeister Project (2019-2026).
// A game's features, from the package's own list (named in features.def).
#include "features.h"

#include "../base/bytes.h"
#include "../base/formnames.h"

namespace krol::game {

namespace {

const char* const kNames[] = {
#define FEATURE(name) #name,
#define LAYOUT(name)
#define FORM(name, type)
#define FORM_TYPE(type, ...)
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE
    "",
};

const char* const kLayoutNames[] = {
#define FEATURE(name)
#define LAYOUT(name) #name,
#define FORM(name, type) #name,
#define FORM_TYPE(type, ...)
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE
    "",
};

// Each form type's value names, as its row lists them.
#define FEATURE(name)
#define LAYOUT(name)
#define FORM(name, type)
#define FORM_TYPE(type, ...) constexpr const char* k##type##Names = #__VA_ARGS__;
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE

// Each layout's form type's value names, or null for a layout that is a number.
const char* const kLayoutValueNames[] = {
#define FEATURE(name)
#define LAYOUT(name) nullptr,
#define FORM(name, type) k##type##Names,
#define FORM_TYPE(type, ...)
#include "features.def"
#undef FORM_TYPE
#undef FORM
#undef LAYOUT
#undef FEATURE
    nullptr,
};

}  // namespace

Features Features::fromNames(const std::vector<std::string>& names, const std::vector<std::pair<std::string, std::string>>& layouts) {
    Features out;
    for (const std::string& n : names) {
        size_t i = 0;
        while (i < size_t(Feature::count) && n != kNames[i]) ++i;
        if (i == size_t(Feature::count)) throw Error("The game feature table names a feature this engine does not know: " + n);
        out.bits_[i] = true;
    }
    for (const auto& [n, text] : layouts) {
        size_t i = 0;
        while (i < size_t(Layout::count) && n != kLayoutNames[i]) ++i;
        if (i == size_t(Layout::count)) throw Error("The game feature table names a layout this engine does not know: " + n);
        out.layouts_[i] = layoutFromText(kLayoutValueNames[i], n, text);
    }
    return out;
}

const char* Features::name(Feature f) {
    return size_t(f) < size_t(Feature::count) ? kNames[size_t(f)] : "";
}

const char* Features::valueNames(Layout l) {
    return size_t(l) < size_t(Layout::count) ? kLayoutValueNames[size_t(l)] : nullptr;
}

int Features::valueIndex(Layout l, const std::string& name) {
    const char* names = valueNames(l);
    return names ? formValueIndex(names, name) : 0;
}

}  // namespace krol::game
