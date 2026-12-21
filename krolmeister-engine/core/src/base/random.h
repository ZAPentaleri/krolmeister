// Part of the Krolmeister Project (2019-2026).

// Random whole numbers in a range, dealt the same on every platform. The C++ standard leaves how a
// uniform_int_distribution turns a generator's numbers into a range to each library, so the same seed gives
// different shuffles on different platforms (Microsoft's library against the one the Android and browser
// builds use). This deals exactly as that library (LLVM's libc++) does, so that games, tests and recorded
// routes go the same way everywhere, and recordings stay valid across platforms.
//
// The way: the range's size is taken in a 32-bit unsigned type (or the type's own, if wider); the fewest bits
// that can hold it are taken from one number of the generator (its lowest bits), and taken again while the
// result is not within the range.
#pragma once

#include <bit>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace krol {

template <class T>
class UniformInt {
public:
    UniformInt(T least, T most) : least_(least), most_(most) {}

    template <class G>
    T operator()(G& g) const {
        using U = std::conditional_t<(sizeof(T) <= sizeof(uint32_t)), uint32_t, std::make_unsigned_t<T>>;
        const U span = U(U(most_) - U(least_) + U(1));
        if (span == 1) return least_;
        constexpr int digits = std::numeric_limits<U>::digits;
        auto draw = [&g]() { return uint32_t(g() - G::min()); };
        if (span == 0) {
            // (The whole of the type: one number of the generator, or two for a type of 64 bits.)
            if constexpr (digits <= 32) return T(U(draw()));
            else {
                const U high = U(draw());
                return T(U(high << 32) | U(draw()));
            }
        }
        int bits = digits - std::countl_zero(span) - 1;
        if ((span & (std::numeric_limits<U>::max() >> (digits - bits))) != 0) ++bits;
        const uint32_t mask = bits >= 32 ? 0xFFFFFFFFu : uint32_t((1u << bits) - 1u);
        U u;
        do {
            u = U(draw() & mask);
        } while (u >= span);
        return T(U(u + U(least_)));
    }

private:
    T least_, most_;
};

}  // namespace krol
