// The random source of the generated tests.
//
// Gore's tests draw from Go's math/rand, whose sequences cannot be reproduced here. This source
// draws from std::mt19937_64, whose output the standard fixes, and maps it to bounded integers and
// to [0, 1) itself: the distributions of the standard library differ between implementations, and
// a seed must give the same problems everywhere.
#pragma once

#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>

namespace sampling {

// Source is a seeded stream of random numbers with the two draws that the generators use.
class Source {
  public:
    explicit Source(std::uint64_t seed) : engine_(seed) {}

    // intn returns a uniform integer in [0, n). A bound that is not positive violates a precondition.
    int intn(int n) {
        if (n <= 0) {
            throw std::invalid_argument("sampling::Source::intn needs a positive bound");
        }
        const std::uint64_t bound = static_cast<std::uint64_t>(n);
        // 2^64 mod bound: a draw below it is taken again, or the low remainders would be favoured
        const std::uint64_t excess = (std::numeric_limits<std::uint64_t>::max() - bound + 1) % bound;
        std::uint64_t draw = engine_();
        while (draw < excess) {
            draw = engine_();
        }
        return static_cast<int>(draw % bound);
    }

    // float64 returns a uniform multiple of 2^-53 in [0, 1).
    double float64() { return static_cast<double>(engine_() >> discarded_bits) * unit; }

  private:
    // mantissa_bits is the precision of a double: that many random bits make every result exact.
    static constexpr int mantissa_bits = std::numeric_limits<double>::digits;
    static constexpr int discarded_bits = std::numeric_limits<std::uint64_t>::digits - mantissa_bits;
    static constexpr double unit = 1.0 / static_cast<double>(std::uint64_t{1} << mantissa_bits);

    std::mt19937_64 engine_;
};

}  // namespace sampling
