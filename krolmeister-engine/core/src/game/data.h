// Part of the Krolmeister Project (2019-2026).

// Reading of chunk files ("DATA" forms) and of the fixed-layout records inside them.
#pragma once

#include "../base/bytes.h"
#include "leftover.h"
#include "../testaids/testhooks.h"
#include "../base/fallback.h"

#include <cstring>
#include <memory>

namespace krol::game {

struct Rect {
    int32_t left = 0, top = 0, right = 0, bottom = 0;  // right and bottom are exclusive

    int32_t width() const { return right - left; }
    int32_t height() const { return bottom - top; }
    bool empty() const { return right <= left || bottom <= top; }
    bool contains(int32_t x, int32_t y) const { return x >= left && x < right && y >= top && y < bottom; }
    Rect moved(int32_t dx, int32_t dy) const { return {left + dx, top + dy, right + dx, bottom + dy}; }
    Rect clipped(const Rect& o) const;
};

struct Chunk {
    std::string tag;  // trailing spaces and NULs removed
    Bytes data;
    // (A record's chunk, "ACT") the whole chunk file it lies in and where its data starts there, for a reading that
    // goes on past its end (see In::readOn); none for other chunks.
    std::shared_ptr<const Bytes> file;
    size_t at = 0;
};

// The chunks of a chunk file in order. Nested forms are flattened.
std::vector<Chunk> parseChunks(const Bytes& file);

// A form of the original's that writes one value (a text from the package, as C's printf reads it) filled in: its
// number place ("%d", "%i", "%u" or "%f", with C's flags, and a width and places each given or "*") takes `value`,
// each "*" the next of `stars` (a width below zero meaning the figures to the left, places below zero C's six), each
// "%s" the next of `words`, "%%" a percent sign. A place after the first number place gets nothing; anything else
// stays as it stands. Built from these characters only, so no form a package holds is handed to C as it is.
std::string fillValueForm(const std::string& form, const std::vector<int>& stars, double value,
                          const std::vector<std::string>& words = {});

// The sizes a game's records are read in, as the package's `record_units` gives them: a name, a scene change, a
// condition after a record's own data and a sound description. The first two engines read smaller ones (10, 8, 12,
// 34) than every later engine (33, 20, 16, 49).
struct RecordUnits {
    uint8_t name = 33, sceneChange = 20, condition = 16, sound = 49;
    bool smallSizes() const { return sceneChange == 8; }
};

// (Games 16 and 17) A warning a record's reader gives through the game's error routine:
// its error and module as the names of the package's program texts ("program-error"), with the numbers and texts its
// form takes. The original reads a record as it would first run, so these are kept with the record and given then
// (see loadRecord and Engine::firstRunRefused). Texts already made (the size warning's) go in `text`. A fatal one is
// the error routine's fatal error: the game ends there.
struct ReadWarning {
    std::string form, module;
    std::vector<int64_t> numbers;
    std::vector<std::string> texts;
    std::string text;
    bool fatal = false;
};
// The record readers' warnings' form (the warningsForm layout; see src/chunk/features.def).
enum class WarningsForm : uint8_t;
struct ReadWarnings {
    WarningsForm game{};
    bool debugOutput = false;  // the hidden DebugOutput setting, which some of the checks themselves wait on
    std::vector<ReadWarning> list;
};

// A cursor over a record. Reading past the end throws Error.
class In {
public:
    In(const uint8_t* data, size_t size) : p_(data), size_(size), limit_(size) {}
    explicit In(const Bytes& b) : In(b.data(), b.size()) {}

    size_t pos() const { return pos_; }
    size_t remaining() const { return pos_ >= size_ ? 0 : size_ - pos_; }
    // (Game 16: a record's reader walks a bare pointer through the scene file's data with no
    // end, so a reading that goes past the record's own data reads on in the bytes after it, the next chunks of its
    // file, `following` bytes in all from the record's start. Past the file's end the original reads leftover memory,
    // which is emergent: by DD-031 Krolmeister reads it as raw bytes' typed invalid default,
    // leftover.h's kByte (0xCD), for up to kLeftoverSpan bytes, and stops with an error beyond.)
    void readOn(size_t following, bool leftover) {
        if (following > limit_) limit_ = following;
        leftover_ = leftover;
    }
    static constexpr uint8_t kLeftoverByte = krol::leftover::kByte;
    static constexpr size_t kLeftoverSpan = 0x10000;
    // Whether the reading went past the record's own data, and whether it went on into leftover memory.
    bool overran() const { return pos_ > size_; }
    bool readLeftover() const { return padded_ != nullptr; }
    void seek(size_t pos);
#ifdef KROL_TEST_TOOLS
    // (Test tools: the content survey counts what each skip passes over, by its line; see testhooks.h.)
    void skip(size_t n, const std::source_location& at = std::source_location::current()) {
        need(n);
        testhooks::skipped(p_ + pos_, n, at);
        pos_ += n;
    }
#else
    void skip(size_t n) { need(n); pos_ += n; }
#endif

#ifdef KROL_TEST_TOOLS
    // (Test tools: the content survey counts the values each line of a reader reads; see testhooks.h.)
    using At = std::source_location;
    uint8_t u8(const At& at = At::current()) { need(1); testhooks::value(p_[pos_], at); return p_[pos_++]; }
    uint16_t u16(const At& at = At::current()) {
        need(2);
        pos_ += 2;
        const uint16_t v = le16(p_ + pos_ - 2);
        testhooks::value(v, at);
        return v;
    }
    int16_t s16(const At& at = At::current()) { return int16_t(u16(at)); }
    uint32_t u32(const At& at = At::current()) {
        need(4);
        pos_ += 4;
        const uint32_t v = le32(p_ + pos_ - 4);
        testhooks::value(v, at);
        return v;
    }
    int32_t s32(const At& at = At::current()) { return int32_t(u32(at)); }
    float f32(const At& at = At::current()) {
        const uint32_t bits = u32(at);
        float f = 0;
        std::memcpy(&f, &bits, 4);
        return f;
    }
    Rect rect(const At& at = At::current());
    Rect rect16(const At& at = At::current());
    bool rectsAsWritten = false;
#else
    uint8_t u8() { need(1); return p_[pos_++]; }
    uint16_t u16() { need(2); pos_ += 2; return le16(p_ + pos_ - 2); }
    int16_t s16() { return int16_t(u16()); }
    uint32_t u32() { need(4); pos_ += 4; return le32(p_ + pos_ - 4); }
    int32_t s32() { return int32_t(u32()); }
    // A 4-byte IEEE float.
    float f32() {
        const uint32_t bits = u32();
        float f = 0;
        std::memcpy(&f, &bits, 4);
        return f;
    }
    // Rects are stored with inclusive right and bottom edges; an all-zero rect is empty. With rectsAsWritten (game 17's
    // scene records, as it reads and uses every rectangle: right and bottom just outside) they are taken as
    // they are.
    Rect rect();
    bool rectsAsWritten = false;
    // The same in four 16-bit words (game 1's boot data has rects of both sizes).
    Rect rect16();
#endif
    // A fixed-size text field, by default a resource name of the units' size (33 bytes unless the record's units say
    // otherwise).
#ifdef KROL_TEST_TOOLS
    // (Test tools: the content survey counts what each name field held, by the line reading it; see testhooks.h.)
    std::string name(size_t n = 0, const std::source_location& at = std::source_location::current());
#else
    std::string name(size_t n = 0);
#endif
    // The units the record is laid out in (set for a record of a game whose package gives them).
    RecordUnits units;
    // Text stored as several NUL-separated pieces in a field of n bytes.
    std::string pieces(size_t n);
    // (Games 16 and 17) Where the record's reader keeps its warnings; none for other games and outside loadRecord.
    ReadWarnings* warnings = nullptr;
    WarningsForm warningsGame() const { return warnings ? warnings->game : WarningsForm{}; }
    bool warningsDebug() const { return warnings && warnings->debugOutput; }
    void warn(std::string form, std::string module, std::vector<int64_t> numbers = {}, std::vector<std::string> texts = {}) {
        if (warnings) warnings->list.push_back({std::move(form), std::move(module), std::move(numbers), std::move(texts), {}});
    }
    // The error routine's fatal error, kept so (see ReadWarning).
    void warnFatal(std::string form, std::string module) {
        if (warnings) warnings->list.push_back({std::move(form), std::move(module), {}, {}, {}, true});
    }

private:
    void need(size_t n);

    const uint8_t* p_;
    size_t size_;
    size_t limit_;
    size_t pos_ = 0;
    bool leftover_ = false;
    std::shared_ptr<Bytes> padded_;  // (see readOn) the bytes read on, with the leftover span after them
};

}  // namespace krol::game
