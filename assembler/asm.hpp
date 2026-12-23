#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mips {

// "$t0" -> 8, "$8" -> 8. Must start with '$'.
std::uint8_t parse_register(const std::string& text);

// Splits one line into its mnemonic and operands, dropping commas, extra spaces and # comments.
//   "add $t2, $t0, $t1   # sum"  -> {"add", "$t2", "$t0", "$t1"}
//   "lw $t0, 4($s0)"             -> {"lw", "$t0", "4($s0)"}
//   ""  or  "   # only a comment" -> {}
std::vector<std::string> split_line(const std::string& line);

// One line of assembly -> one instruction word.
//   "add $t2, $t0, $t1" -> 0x01095020
// Throws std::invalid_argument for an unknown mnemonic, a bad register,
// or the wrong number of operands.
std::uint32_t assemble_line(const std::string& line);

}  // namespace mips
