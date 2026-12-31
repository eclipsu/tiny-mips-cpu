#include "fpu.hpp"

namespace mips {

namespace {

// Fold all discarded bits into the low bit for rounding.
std::uint32_t shift_right_sticky(std::uint32_t value, std::uint32_t shift) {
    if (shift == 0) {
        return value;
    }

    if (shift >= 32) {
        return value != 0;
    }

    std::uint32_t mask = (1u << shift) + ~0u;
    std::uint32_t sticky = (value & mask) != 0;

    return (value >> shift) | sticky;
}

}  // namespace

std::uint32_t add_s(std::uint32_t a, std::uint32_t b) {
    std::uint32_t sign_a = a >> 31;
    std::uint32_t sign_b = b >> 31;

    std::uint32_t exp_a = (a >> 23) & 0xFF;
    std::uint32_t exp_b = (b >> 23) & 0xFF;

    std::uint32_t frac_a = a & 0x7FFFFF;
    std::uint32_t frac_b = b & 0x7FFFFF;

    // Return a canonical quiet NaN for NaN inputs or opposite infinities.
    constexpr std::uint32_t quiet_nan = 0x7FC00000u;

    if ((exp_a == 0xFFu && frac_a != 0) ||
        (exp_b == 0xFFu && frac_b != 0)) {
        return quiet_nan;
    }

    if (exp_a == 0xFFu && exp_b == 0xFFu &&
        sign_a != sign_b) {
        return quiet_nan;
    }

    if (exp_a == 0xFFu) {
        return a;
    }

    if (exp_b == 0xFFu) {
        return b;
    }

    // Only normal numbers have an implicit leading one.
    if (exp_a != 0 && exp_a != 0xFF) {
        frac_a |= 0x800000;
    }

    if (exp_b != 0 && exp_b != 0xFF) {
        frac_b |= 0x800000;
    }

    // Reserve guard, round and sticky bits before alignment.
    frac_a <<= 3;
    frac_b <<= 3;

    // Subnormals use the same effective exponent as the smallest normal.
    if (exp_a == 0) {
        exp_a = 1;
    }

    if (exp_b == 0) {
        exp_b = 1;
    }

    // Align both significands to the larger exponent.
    if (exp_a > exp_b) {
        std::uint32_t diff = exp_a + (~exp_b + 1u);
        frac_b = shift_right_sticky(frac_b, diff);
        exp_b = exp_a;
    } else if (exp_b > exp_a) {
        std::uint32_t diff = exp_b + (~exp_a + 1u);
        frac_a = shift_right_sticky(frac_a, diff);
        exp_a = exp_b;
    }

    std::uint32_t result_sign;
    std::uint32_t result_frac;
    std::uint32_t result_exp = exp_a;

    // For opposite signs, keep the sign of the larger magnitude.
    if (sign_a == sign_b) {
        result_frac = frac_a + frac_b;
        result_sign = sign_a;
    } else if (frac_a > frac_b) {
        result_frac = frac_a + (~frac_b + 1u);
        result_sign = sign_a;
    } else if (frac_b > frac_a) {
        result_frac = frac_b + (~frac_a + 1u);
        result_sign = sign_b;
    } else {
        return 0u;  // Exact cancellation.
    }

    // Shift a carry back from bit 27 to bit 26.
    if (result_frac & (1u << 27)) {
        result_frac = shift_right_sticky(result_frac, 1);
        result_exp += 1u;
    }

    // Stop at exponent 1 so the result can become subnormal.
    while (result_frac != 0 && (result_frac & (1u << 26)) == 0 && result_exp > 1) {
        result_frac <<= 1;
        result_exp += ~0u;  // Decrement using unsigned wraparound.
    }

    std::uint32_t guard = (result_frac >> 2) & 1u;
    std::uint32_t round_bit = (result_frac >> 1) & 1u;
    std::uint32_t sticky = result_frac & 1u;

    result_frac >>= 3;
    // At an exact tie, increment only if the retained low bit is odd.
    if (guard && (round_bit || sticky || (result_frac & 1u))) {
        result_frac += 1u;
    }

    // Rounding can carry into the next exponent.
    if (result_frac & (1u << 24)) {
        result_frac >>= 1;
        result_exp += 1u;
    }

    if (result_exp >= 255u) {
        return (result_sign << 31) | 0x7F800000u;
    }

    // Zero and subnormal results have no hidden bit.
    if ((result_frac & 0x800000u) == 0) {
        result_exp = 0;
    }

    return (result_sign << 31) |
            (result_exp << 23) |
            (result_frac & 0x7FFFFFu);
}
}  // namespace mips
