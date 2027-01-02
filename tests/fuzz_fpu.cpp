// Compare add.s with native binary32 addition on reproducible finite inputs.
#include "fpu.hpp"

#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>

namespace {

static_assert(sizeof(float) == sizeof(std::uint32_t) &&
              std::numeric_limits<float>::is_iec559 &&
              std::numeric_limits<float>::digits == 24,
              "This test requires IEEE 754 binary32 floats");

std::uint32_t finite_bits(std::mt19937& rng) {
    std::uint32_t bits;
    do {
        bits = rng();
    } while ((bits & 0x7F800000u) == 0x7F800000u);
    return bits;
}

// Copy the bit patterns without converting their numerical values.
std::uint32_t reference_add(std::uint32_t a, std::uint32_t b) {
    float x, y;
    std::memcpy(&x, &a, sizeof(x));
    std::memcpy(&y, &b, sizeof(y));
    const float sum = x + y;
    std::uint32_t bits;
    std::memcpy(&bits, &sum, sizeof(bits));
    return bits;
}

}  // namespace

int main() {
    constexpr unsigned seed = 42;
    constexpr unsigned cases = 100000;
    std::mt19937 rng(seed);

    for (unsigned i = 0; i < cases; ++i) {
        const auto a = finite_bits(rng);
        const auto b = finite_bits(rng);
        const auto expected = reference_add(a, b);
        const auto actual = mips::add_s(a, b);
        if (actual != expected) {
            std::cerr << "add.s mismatch at case " << i + 1 << " (seed " << seed
                      << ")\n" << std::hex << "a=0x" << a << " b=0x" << b
                      << " expected=0x" << expected << " actual=0x" << actual << '\n';
            return 1;
        }
    }

    std::cout << "add.s: " << cases << " finite pairs passed (seed " << seed << ")\n";
    return 0;
}
