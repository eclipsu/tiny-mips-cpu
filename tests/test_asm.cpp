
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

using Words = std::vector<std::uint32_t>;
using Lines = std::vector<std::string>;

static std::string show_words(const Words& v) {
    std::string s = "{";
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + hex(v[i], 8);
    return s + "}";
}

static void check_program(const std::string& label, const Lines& lines, const Words& want) {
    Words got;
    try {
        got = assemble(lines);
    } catch (const std::exception& e) {
        check(label, std::string("threw: ") + e.what(), show_words(want));
        return;
    }
    check(label, show_words(got), show_words(want));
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
            check_tokens("lw $t0, 4($s0)", {"lw", "$t0", "4", "$s0"});
            check_tokens("jr $ra", {"jr", "$ra"});
            check_tokens("", {});
            check_tokens("      ", {});
            check_tokens("# only a comment", {});
            check_tokens("   # indented comment, add $t0", {});
        });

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

        section("7. Numbers: decimal, negative, hex", [] {
            auto num = [](const std::string& text, std::int32_t want) {
                std::int32_t got = 0;
                try {
                    got = parse_number(text);
                } catch (const std::exception& e) {
                    check("\"" + text + "\" is " + std::to_string(want), std::string("threw: ") + e.what(),
                          std::to_string(want));
                    return;
                }
                check("\"" + text + "\" is " + std::to_string(want), static_cast<long long>(got),
                      static_cast<long long>(want));
            };
            num("0", 0);
            num("10", 10);
            num("-6", -6);
            num("32767", 32767);
            num("-32768", -32768);
            num("0x100", 256);
            num("0xFFFF", 65535);
            num("0x1f", 31);
            num("-0x8000", -32768);

            expect_throws<std::invalid_argument>("\"\" is not a number", "std::invalid_argument",
                                                 [] { parse_number(""); });
            expect_throws<std::invalid_argument>("\"abc\" is not a number", "std::invalid_argument",
                                                 [] { parse_number("abc"); });
            expect_throws<std::invalid_argument>("\"12x\" is not a number", "std::invalid_argument",
                                                 [] { parse_number("12x"); }, "stoi happily reads the 12 and stops");
            expect_throws<std::invalid_argument>("\"0x\" is not a number", "std::invalid_argument",
                                                 [] { parse_number("0x"); }, "same trap: it reads the 0");
            expect_throws<std::invalid_argument>("\"$t0\" is not a number", "std::invalid_argument",
                                                 [] { parse_number("$t0"); });
            expect_throws<std::invalid_argument>("\"99999999999\" is too big", "std::invalid_argument",
                                                 [] { parse_number("99999999999"); },
                                                 "stoi throws std::out_of_range here, not invalid_argument");
        });

        section("8. I-type arithmetic: rt, rs, imm", [] {
            check_word("addi $t0, $zero, 5", 0x20080005u);
            check_word("addi $t0, $t0, -6", 0x2108FFFAu);
            check_word("addi $t0, $t0, 32767", 0x21087FFFu);
            check_word("addi $t0, $t0, -32768", 0x21088000u);
            check_word("slti $t1, $t0, 10", 0x2909000Au);
            check_word("andi $t2, $t0, 255", 0x310A00FFu);
            check_word("ori $t0, $zero, 65535", 0x3408FFFFu);

            std::uint32_t hex_imm = 0;
            try { hex_imm = assemble_line("addi $t0, $t0, 0x10"); } catch (...) {}
            check("\"addi $t0, $t0, 0x10\" is the same word as 16", hex(hex_imm, 8), hex(0x21080010u, 8));
        });

        section("9. Immediates have to fit in 16 bits", [] {
            expect_throws<std::invalid_argument>("addi 32768 is too big (signed: -32768..32767)", "std::invalid_argument",
                                                 [] { assemble_line("addi $t0, $t0, 32768"); });
            expect_throws<std::invalid_argument>("addi -32769 is too small", "std::invalid_argument",
                                                 [] { assemble_line("addi $t0, $t0, -32769"); });
            expect_throws<std::invalid_argument>("ori -1 is an error (unsigned: 0..65535)", "std::invalid_argument",
                                                 [] { assemble_line("ori $t0, $t0, -1"); },
                                                 "andi/ori zero-extend, so negative makes no sense");
            expect_throws<std::invalid_argument>("ori 65536 is too big", "std::invalid_argument",
                                                 [] { assemble_line("ori $t0, $t0, 65536"); });
            expect_throws<std::invalid_argument>("addi with a register instead of a number", "std::invalid_argument",
                                                 [] { assemble_line("addi $t0, $t0, $t1"); });
            expect_throws<std::invalid_argument>("addi with a missing operand", "std::invalid_argument",
                                                 [] { assemble_line("addi $t0, $t0"); });
        });

        section("10. Shift by a constant: rd, rt, shamt", [] {
            check_word("sll $t0, $t1, 4", 0x00094100u);
            check_word("srl $t0, $t1, 31", 0x000947C2u);
            check_word("sra $s0, $t2, 1", 0x000A8043u);
            check_word("sll $t0, $t1, 0", 0x00094000u);
            check_word("sll $zero, $zero, 0", 0x00000000u);

            expect_throws<std::invalid_argument>("shamt 32 is too big (5 bits: 0..31)", "std::invalid_argument",
                                                 [] { assemble_line("sll $t0, $t1, 32"); });
            expect_throws<std::invalid_argument>("shamt -1 is an error", "std::invalid_argument",
                                                 [] { assemble_line("sll $t0, $t1, -1"); });
            expect_throws<std::invalid_argument>("sll with a register instead of a number", "std::invalid_argument",
                                                 [] { assemble_line("sll $t0, $t1, $t2"); },
                                                 "that's sllv, not sll");
            expect_throws<std::invalid_argument>("sll with a missing operand", "std::invalid_argument",
                                                 [] { assemble_line("sll $t0, $t1"); });
        });

        section("11. Shift by a register: rd, rt, rs", [] {
            check_word("sllv $t0, $t1, $t2", 0x01494004u);
            check_word("srlv $s0, $s1, $a0", 0x00918006u);

            expect_throws<std::invalid_argument>("sllv with a number instead of a register", "std::invalid_argument",
                                                 [] { assemble_line("sllv $t0, $t1, 4"); },
                                                 "that's sll, not sllv");
            expect_throws<std::invalid_argument>("sllv with a missing operand", "std::invalid_argument",
                                                 [] { assemble_line("sllv $t0, $t1"); });
        });

        section("12. jr: just rs", [] {
            check_word("jr $ra", 0x03E00008u);
            check_word("jr $t0", 0x01000008u);

            expect_throws<std::invalid_argument>("jr with no register", "std::invalid_argument",
                                                 [] { assemble_line("jr"); });
            expect_throws<std::invalid_argument>("jr with two registers", "std::invalid_argument",
                                                 [] { assemble_line("jr $ra, $t0"); });
        });

        section("13. mult/div: rs, rt (the answer goes to HI and LO)", [] {
            check_word("mult $t0, $t1", 0x01090018u);
            check_word("multu $t0, $t1", 0x01090019u);
            check_word("div $s0, $s1", 0x0211001Au);
            check_word("divu $t0, $t1", 0x0109001Bu);

            expect_throws<std::invalid_argument>("mult with one register", "std::invalid_argument",
                                                 [] { assemble_line("mult $t0"); });
            expect_throws<std::invalid_argument>("mult with three registers", "std::invalid_argument",
                                                 [] { assemble_line("mult $t0, $t1, $t2"); },
                                                 "real MIPS mult has no rd, the result goes to HI/LO");
        });

        section("14. mfhi/mflo: just rd", [] {
            check_word("mfhi $t2", 0x00005010u);
            check_word("mflo $s0", 0x00008012u);

            expect_throws<std::invalid_argument>("mfhi with no register", "std::invalid_argument",
                                                 [] { assemble_line("mfhi"); });
            expect_throws<std::invalid_argument>("mflo with two registers", "std::invalid_argument",
                                                 [] { assemble_line("mflo $t0, $t1"); });
        });

        section("15. lui: rt, imm (unsigned 16 bits)", [] {
            check_word("lui $t0, 4097", 0x3C081001u);
            check_word("lui $at, 65535", 0x3C01FFFFu);

            std::uint32_t hex_imm = 0;
            try { hex_imm = assemble_line("lui $t0, 0x1001"); } catch (...) {}
            check("\"lui $t0, 0x1001\" is the same word as 4097", hex(hex_imm, 8), hex(0x3C081001u, 8));

            expect_throws<std::invalid_argument>("lui -1 is an error (0..65535)", "std::invalid_argument",
                                                 [] { assemble_line("lui $t0, -1"); });
            expect_throws<std::invalid_argument>("lui 65536 is too big", "std::invalid_argument",
                                                 [] { assemble_line("lui $t0, 65536"); });
            expect_throws<std::invalid_argument>("lui with a missing number", "std::invalid_argument",
                                                 [] { assemble_line("lui $t0"); });
            expect_throws<std::invalid_argument>("lui with a register instead of a number", "std::invalid_argument",
                                                 [] { assemble_line("lui $t0, $t1"); });
        });

        section("16. lw/sw: rt, offset(rs)", [] {
            check_word("lw $t0, 4($s0)", 0x8E080004u);
            check_word("sw $t2, 256($zero)", 0xAC0A0100u);
            check_word("lw $ra, -4($sp)", 0x8FBFFFFCu);
            check_word("lw $t0, 0($t1)", 0x8D280000u);

            std::uint32_t hex_off = 0;
            try { hex_off = assemble_line("lw $t0, 0x10($s0)"); } catch (...) {}
            check("\"lw $t0, 0x10($s0)\" is the same word as 16($s0)", hex(hex_off, 8), hex(0x8E080010u, 8));
        });

        section("17. lw/sw errors", [] {
            expect_throws<std::invalid_argument>("no parentheses: \"lw $t0, 4\"", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0, 4"); });
            expect_throws<std::invalid_argument>("missing ): \"lw $t0, 4($s0\"", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0, 4($s0"); });
            expect_throws<std::invalid_argument>("bad register inside: \"lw $t0, 4(t0)\"", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0, 4(t0)"); });
            expect_throws<std::invalid_argument>("bad offset: \"lw $t0, abc($s0)\"", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0, abc($s0)"); });
            expect_throws<std::invalid_argument>("offset 32768 is too big (signed 16 bits)", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0, 32768($s0)"); });
            expect_throws<std::invalid_argument>("lw with a missing operand", "std::invalid_argument",
                                                 [] { assemble_line("lw $t0"); });
        });

        section("18. beq/bne: rs, rt, offset (counted in instructions, from pc + 4)", [] {
            check_word("beq $t0, $t1, -3", 0x1109FFFDu);
            check_word("bne $t1, $zero, -6", 0x1520FFFAu);
            check_word("beq $zero, $zero, 0", 0x10000000u);
            check_word("bne $s0, $s1, 32767", 0x16117FFFu);

            expect_throws<std::invalid_argument>("offset 32768 is too big (signed 16 bits)", "std::invalid_argument",
                                                 [] { assemble_line("beq $t0, $t1, 32768"); });
            expect_throws<std::invalid_argument>("beq with a register instead of an offset", "std::invalid_argument",
                                                 [] { assemble_line("beq $t0, $t1, $t2"); });
            expect_throws<std::invalid_argument>("beq with a missing operand", "std::invalid_argument",
                                                 [] { assemble_line("beq $t0, $t1"); });
        });

        section("19. j/jal: a byte address, stored divided by 4", [] {
            check_word("j 0x10", 0x08000004u);
            check_word("jal 0x40", 0x0C000010u);
            check_word("j 0x0", 0x08000000u);

            std::uint32_t dec = 0;
            try { dec = assemble_line("j 16"); } catch (...) {}
            check("\"j 16\" is the same word as j 0x10", hex(dec, 8), hex(0x08000004u, 8));

            std::uint32_t top = 0;
            try { top = assemble_line("j 0x0FFFFFFC"); } catch (...) {}
            check("\"j 0x0FFFFFFC\" is the biggest jump (26 bits of 1s)", hex(top, 8), hex(0x0BFFFFFFu, 8));

            expect_throws<std::invalid_argument>("j 6 is an error (not a multiple of 4)", "std::invalid_argument",
                                                 [] { assemble_line("j 6"); },
                                                 "instructions are 4 bytes, so a jump target is always a multiple of 4");
            expect_throws<std::invalid_argument>("j 0x10000000 is too far (doesn't fit in 26 bits after / 4)",
                                                 "std::invalid_argument", [] { assemble_line("j 0x10000000"); });
            expect_throws<std::invalid_argument>("j -4 is an error", "std::invalid_argument",
                                                 [] { assemble_line("j -4"); });
            expect_throws<std::invalid_argument>("j with a register (that's jr)", "std::invalid_argument",
                                                 [] { assemble_line("j $ra"); });
            expect_throws<std::invalid_argument>("j with nothing", "std::invalid_argument",
                                                 [] { assemble_line("j"); });
        });

        section("20. A whole program: blank lines and comments make no words", [] {
            check_program("two instructions with junk between them",
                          {"addi $t0, $zero, 3", "", "   ", "# a comment", "add $t1, $t0, $t0   # double it"},
                          {0x20080003u, 0x01084820u});
            check_program("an empty program is no words", {}, {});
        });

        section("21. A loop: branch back to a label", [] {
            check_program("bne back to loop is -2 (from pc + 4 = 12 back to 4)",
                          {"addi $t0, $zero, 3",
                           "loop:",
                           "addi $t0, $t0, -1",
                           "bne $t0, $zero, loop"},
                          {0x20080003u, 0x2108FFFFu, 0x1500FFFEu});
            check_program("label on the same line as the instruction",
                          {"addi $t0, $zero, 3",
                           "loop: addi $t0, $t0, -1",
                           "bne $t0, $zero, loop"},
                          {0x20080003u, 0x2108FFFFu, 0x1500FFFEu});
        });

        section("22. Branch forward to a label that comes later", [] {
            check_program("beq forward to done is +2 (from pc + 4 = 4 to 12)",
                          {"beq $t0, $zero, done",
                           "addi $t1, $t1, 1",
                           "addi $t1, $t1, 1",
                           "done:",
                           "add $t2, $t1, $t1"},
                          {0x11000002u, 0x21290001u, 0x21290001u, 0x01295020u});
        });

        section("23. j and jal to a label (the label's address / 4)", [] {
            check_program("jal func, then j back to main",
                          {"main: jal func",
                           "j main",
                           "func: jr $ra"},
                          {0x0C000002u, 0x08000000u, 0x03E00008u});
        });

        section("24. Label errors", [] {
            expect_throws<std::invalid_argument>("branch to a label that doesn't exist", "std::invalid_argument",
                                                 [] { assemble({"bne $t0, $zero, nowhere"}); });
            expect_throws<std::invalid_argument>("the same label twice", "std::invalid_argument",
                                                 [] { assemble({"loop:", "add $t0, $t0, $t0", "loop:", "j loop"}); });
            expect_throws<std::invalid_argument>("a bad line still throws inside a program", "std::invalid_argument",
                                                 [] { assemble({"add $t0, $t0, $t0", "ad $t0, $t0, $t0"}); });
        });
    });
}
