#pragma once

#include <cstdint>

namespace mips {

// Add two raw IEEE 754 binary32 values, rounding to nearest with ties to even.
std::uint32_t add_s(std::uint32_t a, std::uint32_t b);

}  // namespace mips
