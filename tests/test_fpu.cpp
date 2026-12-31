#include "check.hpp"
#include "fpu.hpp"

#include <cstdint>
#include <string>

using namespace t;
using mips::add_s;

// Compare raw binary32 bits against a fixed answer in both operand orders.
static void check_sum(const std::string& name, std::uint32_t a,
                      std::uint32_t b, std::uint32_t expected) {
    check(name, add_s(a, b), expected);
    if (a != b) {
        check(name + " (swapped)", add_s(b, a), expected);
    }
}

int main() {
    return run("FPU add.s", [] {
        section("1. Signs and normalization", [] {
            check_sum("5.75 + 2.5 = 8.25", 0x40B80000u, 0x40200000u, 0x41040000u);
            check_sum("-5.75 + -2.5 = -8.25", 0xC0B80000u, 0xC0200000u, 0xC1040000u);
            check_sum("5.75 - 2.5 = 3.25", 0x40B80000u, 0xC0200000u, 0x40500000u);
            check_sum("-5.75 + 2.5 = -3.25", 0xC0B80000u, 0x40200000u, 0xC0500000u);
            check_sum("exact cancellation", 0x3F800000u, 0xBF800000u, 0u);
            check_sum("near cancellation", 0x3F800001u, 0xBF800000u, 0x34000000u);
        });

        section("2. Issue #6 rounding cases (nearest, ties to even)", [] {
            check_sum("just below halfway", 0x3F800000u, 0x337FFFFFu, 0x3F800000u);
            check_sum("tie keeps even", 0x3F800000u, 0x33800000u, 0x3F800000u);
            check_sum("just above halfway", 0x3F800000u, 0x33800001u, 0x3F800001u);
            check_sum("tie rounds odd up", 0x3F800001u, 0x33800000u, 0x3F800002u);
            check_sum("carry into exponent", 0x3FFFFFFFu, 0x33800000u, 0x40000000u);
        });

        section("3. Zero, subnormals and overflow", [] {
            check_sum("opposite zeros", 0u, 0x80000000u, 0u);
            check_sum("two negative zeros", 0x80000000u, 0x80000000u, 0x80000000u);
            check_sum("zero preserves -1", 0u, 0xBF800000u, 0xBF800000u);
            check_sum("smallest subnormals", 1u, 1u, 2u);
            check_sum("cross into normal range", 0x007FFFFFu, 1u, 0x00800000u);
            check_sum("cross into subnormal range", 0x00800000u, 0x80000001u, 0x007FFFFFu);
            check_sum("large exponent gap", 0x3F800000u, 1u, 0x3F800000u);
            check_sum("positive overflow", 0x7F7FFFFFu, 0x7F7FFFFFu, 0x7F800000u);
            check_sum("negative overflow", 0xFF7FFFFFu, 0xFF7FFFFFu, 0xFF800000u);
        });

        section("4. Infinities and canonical quiet NaN", [] {
            constexpr std::uint32_t inf = 0x7F800000u;
            constexpr std::uint32_t neg_inf = 0xFF800000u;
            constexpr std::uint32_t qnan = 0x7FC00000u;
            check_sum("infinity plus finite", inf, 0x3F800000u, inf);
            check_sum("negative infinity plus finite", neg_inf, 0x3F800000u, neg_inf);
            check_sum("same infinities", inf, inf, inf);
            check_sum("opposite infinities", inf, neg_inf, qnan);
            check_sum("quiet NaN with payload", 0xFFC00001u, 0u, qnan);
            check_sum("signaling NaN plus infinity", 0x7F800001u, inf, qnan);
        });
    });
}
