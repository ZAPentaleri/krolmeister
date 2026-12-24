// Part of the Krolmeister Project (2019-2026).
// NEO's package fonts through OTS (see fontcheck.h).
#include "fontcheck.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "ots-memory-stream.h"  // (with OTS's interface, ots::OTSContext)

namespace krol::neo {

namespace {

// OTS's first error message (the innermost, most particular one) is kept as the reason; its warnings, about what it
// mended or dropped, are not.
class Context : public ots::OTSContext {
public:
    std::string reason;
    void Message(int level, const char* format, ...) override {
        if (level != 0 || !reason.empty()) return;
        char line[256];
        va_list args;
        va_start(args, format);
        std::vsnprintf(line, sizeof line, format, args);
        va_end(args);
        reason = line;
    }
};

}  // namespace

std::optional<Bytes> checkedFont(const Bytes& file, std::string* why) {
    auto refuse = [why](const std::string& reason) -> std::optional<Bytes> {
        if (why) *why = reason;
        return std::nullopt;
    };
    if (file.size() < 12) return refuse("not a TrueType or OpenType font");
    if (std::memcmp(file.data(), "wOFF", 4) == 0 || std::memcmp(file.data(), "wOF2", 4) == 0) {
        return refuse("a WOFF font (only plain TrueType and OpenType fonts are read)");
    }
    // (The copy OTS writes is about the font's size: room for twice that and a megabyte, at most 256 megabytes.)
    const size_t limit = std::min<size_t>(file.size() * 2 + (size_t(1) << 20), size_t(256) << 20);
    ots::ExpandingMemoryStream out(std::min(file.size(), limit), limit);
    Context context;
    if (!context.Process(&out, file.data(), file.size(), 0)) {
        return refuse(context.reason.empty() ? std::string("OTS could not read it") : context.reason);
    }
    const auto* bytes = static_cast<const uint8_t*>(out.get());
    return Bytes(bytes, bytes + size_t(out.Tell()));
}

bool setPackageFont(game::Typefaces& faces, const std::string& kind, const Bytes& file, std::string* refused) {
    std::string why;
    auto checked = checkedFont(file, &why);
    if (!checked) {
        if (refused) *refused = why;
        faces.set(kind, Bytes{});
        return false;
    }
    return faces.set(kind, std::move(*checked));
}

}  // namespace krol::neo
