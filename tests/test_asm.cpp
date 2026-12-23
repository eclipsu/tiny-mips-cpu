// Assembler tests: text in, instruction words out.
// Run with:  make asm
//
// Every word is checked two ways: against the hex the lectures (and our demo programs) use,
// and by decoding it again: disassemble(decode(word)) must give back the line we assembled.

#include "asm.hpp"
#include "check.hpp"
#include "decode.hpp"
#include "regfile.hpp"

#include <stdexcept>
#include <string>
#include <vector>

using namespace t;
using namespace mips;

using Tokens = std::vector<std::string>;

// Shows a token list as {"add", "$t2"} in PASS / FAIL lines.
static std::string show_tokens(const Tokens& v) {
    std::string s = "{";
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", \"" : "\"") + v[i] + "\"";
    return s + "}";
}

static void check_tokens(const std::string& line, const Tokens& want) {
    Tokens got;
    try {
        got = split_line(line);
    } catch (const std::exception& e) {
        check("split \"" + line + "\"", std::string("threw: ") + e.what(), show_tokens(want));
        return;
    }
    check("split \"" + line + "\"", show_tokens(got), show_tokens(want));
}

// assemble_line(line) == want, and decoding it gives the line back.
static void check_word(const std::string& line, std::uint32_t want) {
    std::uint32_t got = 0;
    try {
        got = assemble_line(line);
    } catch (const std::exception& e) {
        check("\"" + line + "\" assembles", std::string("threw: ") + e.what(), hex(want, 8));
        return;
    }
    check("\"" + line + "\" = " + hex(want, 8), hex(got, 8), hex(want, 8));
    check("  and decodes back to \"" + line + "\"", disassemble(decode(got)), line);
}

int main() {
    return run("Assembler", [] {
        section("1. Registers: by name, by number, and nothing else", [] {
            expect_no_throw("parse_register does not throw for $t0", [] { parse_register("$t0"); });
            for (int r = 0; r < 32; ++r) {
                const std::string name = RegisterFile::name(static_cast<std::uint8_t>(r));
                std::uint8_t got = 255;
                try { got = parse_register(name); } catch (...) {}
                check(name + " is " + std::to_string(r), static_cast<int>(got), r);
            }
            std::uint8_t by_number = 255;
            try { by_number = parse_register("$8"); } catch (...) {}
            check("$8 is 8 (by number)", static_cast<int>(by_number), 8);

            expect_throws<std::invalid_argument>("\"t0\" (no $) is an error", "std::invalid_argument",
                                                 [] { parse_register("t0"); }, "in assembly a register always starts with $");
            expect_throws<std::invalid_argument>("\"$t99\" is an error", "std::invalid_argument",
                                                 [] { parse_register("$t99"); });
            expect_throws<std::invalid_argument>("\"$32\" is an error (only 0..31)", "std::invalid_argument",
                                                 [] { parse_register("$32"); });
            expect_throws<std::invalid_argument>("\"$\" is an error", "std::invalid_argument",
                                                 [] { parse_register("$"); }, "careful: index_of(\"\") reads name[0] of an empty string");
            expect_throws<std::invalid_argument>("\"\" is an error", "std::invalid_argument",
                                                 [] { parse_register(""); }, "check for empty before looking at text[0]");
        });

        section("2. Splitting a line into mnemonic and operands", [] {
            check_tokens("add $t2, $t0, $t1", {"add", "$t2", "$t0", "$t1"});
            check_tokens("add $t2,$t0,$t1", {"add", "$t2", "$t0", "$t1"});
            check_tokens("   add    $t2 ,  $t0,\t$t1   ", {"add", "$t2", "$t0", "$t1"});
            check_tokens("add $t2, $t0, $t1   # sum", {"add", "$t2", "$t0", "$t1"});
            check_tokens("add $t2, $t0, $t1#no space", {"add", "$t2", "$t0", "$t1"});
            check_tokens("lw $t0, 4($s0)", {"lw", "$t0", "4($s0)"});
            check_tokens("jr $ra", {"jr", "$ra"});
            check_tokens("", {});
            check_tokens("      ", {});
            check_tokens("# only a comment", {});
            check_tokens("   # indented comment, add $t0", {});
        });

        // R-type: opcode 0, then rs, rt, rd, shamt (0 here), funct. Assembly order is rd, rs, rt.
        //
        //   add $t2, $t0, $t1 = 0x01095020 = 000000 01000 01001 01010 00000 100000
        //                                    opcode  rs=8  rt=9 rd=10 shamt funct=0x20
        section("3. R-type ALU: add $t2, $t0, $t1 = 0x01095020", [] {
            check_word("add $t2, $t0, $t1", 0x01095020u);
        });

        section("4. The other R-type ALU instructions (same fields, different funct)", [] {
            check_word("sub $t2, $t0, $t1", 0x01095022u);
            check_word("and $t2, $t0, $t1", 0x01095024u);
            check_word("or $t2, $t0, $t1", 0x01095025u);
            check_word("xor $t2, $t0, $t1", 0x01095026u);
            check_word("nor $t2, $t0, $t1", 0x01095027u);
            check_word("slt $t2, $t0, $t1", 0x0109502Au);
        });

        //   add $s0, $a0, $ra = 000000 00100 11111 10000 00000 100000 = 0x009F8020
        section("5. Other registers, and the field order is rd, rs, rt", [] {
            check_word("add $s0, $a0, $ra", 0x009F8020u);
            std::uint32_t by_number = 0;
            try { by_number = assemble_line("add $10, $8, $9"); } catch (...) {}
            check("\"add $10, $8, $9\" is the same word as add $t2, $t0, $t1", hex(by_number, 8),
                  hex(0x01095020u, 8));
            std::uint32_t messy = 0;
            try { messy = assemble_line("  add $t2,$t0 ,$t1   # spaces and a comment"); } catch (...) {}
            check("spaces and comments don't change the word", hex(messy, 8), hex(0x01095020u, 8));
        });

        section("6. Errors", [] {
            expect_throws<std::invalid_argument>("unknown mnemonic \"ad\"", "std::invalid_argument",
                                                 [] { assemble_line("ad $t2, $t0, $t1"); });
            expect_throws<std::invalid_argument>("too few operands: \"add $t2, $t0\"", "std::invalid_argument",
                                                 [] { assemble_line("add $t2, $t0"); });
            expect_throws<std::invalid_argument>("too many operands", "std::invalid_argument",
                                                 [] { assemble_line("add $t2, $t0, $t1, $t3"); });
            expect_throws<std::invalid_argument>("bad register: \"add $t2, $t0, $t99\"", "std::invalid_argument",
                                                 [] { assemble_line("add $t2, $t0, $t99"); });
            expect_throws<std::invalid_argument>("empty line is not an instruction", "std::invalid_argument",
                                                 [] { assemble_line(""); });
        });
    });
}
