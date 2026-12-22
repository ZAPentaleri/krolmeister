// Part of the Krolmeister Project (2019-2026).

// What the engine's two Bink decoders (bink1.cpp and bink2.cpp) have in common: reading bits, a plane of a
// picture, choosing where to start decoding from, turning the planes into a picture to show, and doing two
// things at once.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#ifndef KROL_NO_THREADS
#include <atomic>
#include <condition_variable>
#include <exception>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <type_traits>
#endif
#include <vector>

#include "media.h"

namespace krol::binkcommon {

// A 32-bit pattern read as the float it holds.
inline float floatBits(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

// How many bits a value takes: the place of its highest one bit, counted from one (zero for zero).
inline int bitWidth(uint32_t v) {
    int n = 0;
    for (; v; v >>= 1) ++n;
    return n;
}

// Reads bits from the lowest bit of each byte upward. Reading past the end gives zeros and is remembered.
class BitReader {
public:
    BitReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint32_t peek(int n) const {
        const size_t byte = size_t(pos_ >> 3);
        uint32_t v = 0;
        if (byte + 4 <= size_) {
            v = le32(data_ + byte);
        } else {
            for (size_t i = 0; i < 4 && byte + i < size_; ++i) v |= uint32_t(data_[byte + i]) << (8 * i);
        }
        return (v >> (pos_ & 7)) & ((1u << n) - 1);
    }
    void skip(int n) { pos_ += uint64_t(n); }
    uint32_t bits(int n) {
        if (n > 16) {
            const uint32_t low = bits(16);
            return low | (bits(n - 16) << 16);
        }
        const uint32_t v = peek(n);
        pos_ += uint64_t(n);
        return v;
    }
    bool bit() { return bits(1) != 0; }
    // Counts bits up to one equal to `stop`, which is read too, or up to `limit` of them.
    int unary(int stop, int limit) {
        int n = 0;
        while (n < limit && int(bits(1)) != stop) ++n;
        return n;
    }
    void seekByte(size_t byte) { pos_ = uint64_t(byte) * 8; }
    // Moves on to the next multiple of 32 bits, if not on one.
    void alignWord() { pos_ = (pos_ + 31) & ~uint64_t(31); }
    uint64_t bitsUsed() const { return pos_; }
    size_t bytesUsed() const { return size_t((pos_ + 7) >> 3); }
    bool atEnd() const { return pos_ >= uint64_t(size_) * 8; }
    bool overrun() const { return pos_ > uint64_t(size_) * 8; }

private:
    const uint8_t* data_;
    size_t size_;
    uint64_t pos_ = 0;
};

#ifndef KROL_NO_THREADS
// A second piece of work offered to the helper thread: taken by whichever side reaches it first.
struct OfferedWork {
    void (*run)(void*) = nullptr;
    void* data = nullptr;
    std::atomic<bool> taken{false};
    std::exception_ptr failed;
    std::mutex lock;
    std::condition_variable doneSignal;
    bool done = false;
    bool take() { return !taken.exchange(true); }
    void finish() {
        std::lock_guard<std::mutex> hold(lock);
        done = true;
        doneSignal.notify_all();
    }
    void awaitDone() {
        std::unique_lock<std::mutex> hold(lock);
        doneSignal.wait(hold, [this] { return done; });
    }
};

// One thread kept for the second pieces of work of inParallel, started on first use and kept to the end: a new
// thread for every frame costs more than the work it would share, and may not be given a core in time.
class WorkHelper {
public:
    static WorkHelper* get() {
        static WorkHelper* helper = start();
        return helper;
    }
    void offer(std::shared_ptr<OfferedWork> work) {
        std::lock_guard<std::mutex> hold(lock_);
        queue_.push_back(std::move(work));
        signal_.notify_one();
    }

private:
    static WorkHelper* start() {
        WorkHelper* helper = new WorkHelper();
        try {
            std::thread([helper] { helper->loop(); }).detach();
        } catch (const std::system_error&) {
            delete helper;
            return nullptr;
        }
        return helper;
    }
    void loop() {
        for (;;) {
            std::shared_ptr<OfferedWork> work;
            {
                std::unique_lock<std::mutex> hold(lock_);
                signal_.wait(hold, [this] { return !queue_.empty(); });
                work = std::move(queue_.front());
                queue_.erase(queue_.begin());
            }
            if (!work->take()) continue;  // (done by the side that offered it)
            try {
                work->run(work->data);
            } catch (...) {
                work->failed = std::current_exception();
            }
            work->finish();
        }
    }
    std::mutex lock_;
    std::condition_variable signal_;
    std::vector<std::shared_ptr<OfferedWork>> queue_;
};
#endif

// Runs two pieces of work that do not touch each other's data, at the same time where the platform has threads.
// The second is offered to the helper thread; if the helper has not begun it by the time the first is done, it is
// done here, so the caller never waits on a thread that has not been given a core.
template <class A, class B>
void inParallel(A&& a, B&& b) {
#ifdef KROL_NO_THREADS
    a();
    b();
#else
    WorkHelper* helper = WorkHelper::get();
    if (!helper) {
        a();
        b();
        return;
    }
    // (Shared with the helper's queue, which may pass over it after it is done here.)
    auto work = std::make_shared<OfferedWork>();
    using BType = std::remove_reference_t<B>;
    work->run = [](void* d) { (*static_cast<BType*>(d))(); };
    work->data = const_cast<void*>(static_cast<const void*>(std::addressof(b)));
    helper->offer(work);
    try {
        a();
    } catch (...) {
        if (!work->take()) work->awaitDone();
        throw;
    }
    if (work->take()) {
        b();
    } else {
        work->awaitDone();
        if (work->failed) std::rethrow_exception(work->failed);
    }
#endif
}

inline int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline uint8_t pixel(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

// One plane of a picture: what is shown, inside what is kept (which is rounded up to whole blocks).
struct Plane {
    int width = 0;
    int height = 0;
    int stride = 0;
    Bytes px;

    void shape(int shownWidth, int shownHeight, int keptWidth, int keptHeight) {
        width = shownWidth;
        height = shownHeight;
        stride = keptWidth;
        px.assign(size_t(keptWidth) * size_t(keptHeight), 0);
    }
    uint8_t* at(int x, int y) { return px.data() + size_t(y) * size_t(stride) + size_t(x); }
    const uint8_t* at(int x, int y) const { return px.data() + size_t(y) * size_t(stride) + size_t(x); }
};

// Which frame to start decoding from to reach frame n, when frame `held` is the one decoded last (-1 for none):
// the frame after it, or the last key frame at or before n if that is nearer. `offsets` is the file's frame
// table, whose lowest bit marks a key frame.
inline int64_t startFrame(const std::vector<uint32_t>& offsets, int64_t held, uint32_t n) {
    int64_t from = int64_t(n) < held ? 0 : held + 1;
    for (int64_t k = n; k > from; --k) {
        if (offsets[size_t(k)] & 1) return k;
    }
    return from;
}

// How a file's planes stand for color: brightness from 0 to 255 (the second generation), or from 16 to 235
// as in standard video (the first). Both use standard video's weights.
enum class ColorRange { kFull, kVideo };

// What turns planes into red, green and blue, in 65536ths, with how each sum is rounded.
struct ColorTable {
    int32_t light[256];
    int32_t redAdd[256];
    int32_t blueAdd[256];
    int32_t greenFromRed[256];
    int32_t greenFromBlue[256];
    int32_t round;       // added to red's and blue's sums before the shift
    int32_t greenRound;  // added to green's
    uint8_t limited[1024];  // a sum's value, held to 0..255; sums run from -384 to 639

    explicit ColorTable(ColorRange range) {
        const bool full = range == ColorRange::kFull;
        // Video range (the first generation): brightness times 1.1644, then 1.5960 and 2.0172 for red and blue,
        // 0.8130 and 0.3918 for green, each sum rounded to the nearest.
        // Full range (the second generation), as the Bink 2 DLLs of games 29 to 32 work it:
        // in 16384ths, 1.402 (22970) and 1.772 (29032) for red and blue, 0.714 (11700) and 0.344 (5638) for green;
        // each color sample less 128 taken up 8 bits and multiplied keeping the product's high 16 bits (floored), t;
        // then a part is brightness + ((t + 31) >> 6), green's two t summed before the shift. Here each t is kept in
        // 1024ths of a 65536th, so that the one shift by 16 below gives the same whole numbers.
        for (int v = 0; v < 256; ++v) {
            if (full) {
                const int32_t d = (v - 128) * 256;
                const auto high = [d](int32_t k) {
                    const int32_t p = d * k;
                    return p >= 0 ? p / 65536 : -((-p + 65535) / 65536);
                };
                light[v] = 65536 * v;
                redAdd[v] = high(22970) * 1024;
                blueAdd[v] = high(29032) * 1024;
                greenFromRed[v] = high(-11700) * 1024;
                greenFromBlue[v] = high(-5638) * 1024;
            } else {
                light[v] = 76309 * (v - 16);
                redAdd[v] = 104597 * (v - 128);
                blueAdd[v] = 132201 * (v - 128);
                greenFromRed[v] = -53279 * (v - 128);
                greenFromBlue[v] = -25675 * (v - 128);
            }
        }
        round = full ? 31 * 1024 : 32768;
        greenRound = full ? 31 * 1024 : 32768;
        for (int v = 0; v < 1024; ++v) limited[v] = pixel(v - 384);
    }
};

inline const ColorTable& colorTable(ColorRange range) {
    static const ColorTable full(ColorRange::kFull), video(ColorRange::kVideo);
    return range == ColorRange::kFull ? full : video;
}

// Fills rows `from` up to `to` of `out` (already sized) from the planes; `alpha` may be null.
inline void planesToRgbaRows(const Plane& luma, const Plane& blue, const Plane& red, const Plane* alpha, ColorRange range,
                             Image& out, int from, int to) {
    const ColorTable& c = colorTable(range);
    const uint8_t* const limit = c.limited + 384;
    const int width = int(out.width);
    for (int y = from; y < to; ++y) {
        const uint8_t* ly = luma.at(0, y);
        const uint8_t* lb = blue.at(0, y / 2);
        const uint8_t* lr = red.at(0, y / 2);
        uint8_t* const row = out.rgba.data() + size_t(y) * size_t(width) * 4;
        uint8_t* o = row;
        // One color sample serves two pixels across.
        for (int x = 0; x + 1 < width; x += 2, o += 8) {
            const int cr = lr[x / 2], cb = lb[x / 2];
            const int r = c.redAdd[cr] + c.round, g = c.greenFromBlue[cb] + c.greenFromRed[cr] + c.greenRound, b = c.blueAdd[cb] + c.round;
            const int l0 = c.light[ly[x]], l1 = c.light[ly[x + 1]];
            o[0] = limit[(l0 + r) >> 16];
            o[1] = limit[(l0 + g) >> 16];
            o[2] = limit[(l0 + b) >> 16];
            o[4] = limit[(l1 + r) >> 16];
            o[5] = limit[(l1 + g) >> 16];
            o[6] = limit[(l1 + b) >> 16];
        }
        if (width & 1) {
            const int x = width - 1, cr = lr[x / 2], cb = lb[x / 2], l = c.light[ly[x]];
            o[0] = limit[(l + c.redAdd[cr] + c.round) >> 16];
            o[1] = limit[(l + c.greenFromBlue[cb] + c.greenFromRed[cr] + c.greenRound) >> 16];
            o[2] = limit[(l + c.blueAdd[cb] + c.round) >> 16];
        }
        // Transparency goes in on its own.
        if (alpha) {
            const uint8_t* la = alpha->at(0, y);
            for (int x = 0; x < width; ++x) row[x * 4 + 3] = la[x];
        } else {
            for (int x = 0; x < width; ++x) row[x * 4 + 3] = 255;
        }
    }
}

// Makes the picture to hand out from the planes, on two threads if `twoThreads` (worth it for a big picture).
inline void planesToRgba(const Plane& luma, const Plane& blue, const Plane& red, const Plane* alpha, ColorRange range,
                         Image& out, bool twoThreads) {
    const int height = int(out.height), half = (height / 2) & ~1;
    if (twoThreads) {
        inParallel([&] { planesToRgbaRows(luma, blue, red, alpha, range, out, 0, half); },
                   [&] { planesToRgbaRows(luma, blue, red, alpha, range, out, half, height); });
    } else {
        planesToRgbaRows(luma, blue, red, alpha, range, out, 0, height);
    }
}

}  // namespace krol::binkcommon
