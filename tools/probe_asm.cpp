// Usage: make probe-asm LINE='addi $t0, $t0, -6'
// Prints what each assembler step does with one line. Doesn't check anything, the tests do that.

#include "asm.hpp"
#include "decode.hpp"

#include <bitset>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: " << argv[0] << " '<line, e.g. add $t2, $t0, $t1>'\n";
        return 1;
    }
    const std::string line = argv[1];
    std::cout << "line   \"" << line << "\"\n\n";

    std::vector<std::string> tokens;
    try {
        tokens = mips::split_line(line);
    } catch (const std::exception& e) {
        std::cout << "split_line threw: " << e.what() << "\n";
        return 0;
    }

    std::cout << "tokens (" << tokens.size() << ")\n";
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string& tok = tokens[i];
        std::cout << "  [" << i << "] \"" << tok << "\"";
        if (i == 0) {
            std::cout << "   mnemonic\n";
            continue;
        }
        try {
            int reg = mips::parse_register(tok);
            std::cout << "   register " << reg << "\n";
            continue;
        } catch (const std::exception&) {
        }
        try {
            std::int32_t n = mips::parse_number(tok);
            std::cout << "   number " << n << " (0x" << std::hex << static_cast<std::uint32_t>(n) << std::dec
                      << ")\n";
            continue;
        } catch (const std::exception& e) {
            std::cout << "   not a register or number (" << e.what() << ")\n";
        }
    }

    std::uint32_t word = 0;
    try {
        word = mips::assemble_line(line);
    } catch (const std::exception& e) {
        std::cout << "\nassemble_line threw: " << e.what() << "\n";
        return 0;
    }

    const mips::Instruction i = mips::decode(word);
    std::cout << "\nword   0x" << std::hex << std::setw(8) << std::setfill('0') << word << std::dec << "\n";
    std::cout << "       0b" << std::bitset<32>(word) << "\n\n";
    std::cout << "  opcode " << int(i.opcode) << "  rs " << int(i.rs) << "  rt " << int(i.rt) << "  rd "
              << int(i.rd) << "  shamt " << int(i.shamt) << "  funct " << int(i.funct) << "\n";
    std::cout << "  imm " << i.imm_sext << "  target 0x" << std::hex << i.target << std::dec << "\n";

    const std::string back = mips::disassemble(i);
    std::cout << "\nback   \"" << back << "\"" << (back == line ? "" : "   (differs from the input)") << "\n";
    return 0;
}
