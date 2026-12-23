// Decoder tests: one 32-bit word in, one Instruction out.
// Run with:  make decode
//
// Field layout (Lecture 18):
//   R:  opcode[31:26] rs[25:21] rt[20:16] rd[15:11] shamt[10:6] funct[5:0]
//   I:  opcode[31:26] rs[25:21] rt[20:16] imm[15:0]
//   J:  opcode[31:26] target[25:0]
//
// Each section shows the word split into its fields, so a failure can be checked by hand.
// Tip: `make probe WORD=0x...` prints everything decode() returns for one word.

#include "check.hpp"
#include "decode.hpp"
#include "names.hpp"

#include <string>

using namespace t;
using namespace mips;

int main() {
    return run("Decode", [] {
        // Lecture 21, Example 2.9: 0x2237FFF1 is addi $s7, $s1, -15
        //
        //   0x2237FFF1 = 001000 10001 10111 1111111111110001
        //                opcode  rs    rt   imm
        //                   8    17    23   0xFFF1 = -15 (sign bit set)
        section("1. I-type: addi $s7, $s1, -15 = 0x2237FFF1 (Lecture 21, Ex 2.9)", [] {
            Instruction i = decode(0x2237FFF1u);
            check("op is addi", i.op, Op::Addi, "opcode 8 is addi");
            check("format is I", i.format, Format::I);
            check("opcode = bits 31..26 = 8", i.opcode, 8);
            check("rs = bits 25..21 = 17 ($s1)", i.rs, 17);
            check("rt = bits 20..16 = 23 ($s7)", i.rt, 23);
            check("imm 0xFFF1 sign-extends to -15", i.imm_sext, -15);
            check("disassembles", disassemble(i), std::string("addi $s7, $s1, -15"));
        });

        // Lecture 19, Q6: bne $t1, $zero, loop with a branch offset of -6.
        //
        //   0x1520FFFA = 000101 01001 00000 1111111111111010
        //                opcode  rs    rt   imm
        //                   5     9     0   0xFFFA = -6
        section("2. I-type: bne $t1, $zero, -6 = 0x1520FFFA (Lecture 19, Q6)", [] {
            Instruction i = decode(0x1520FFFAu);
            check("op is bne", i.op, Op::Bne, "opcode 5 is bne");
            check("rs is 9 ($t1)", i.rs, 9);
            check("rt is 0 ($zero)", i.rt, 0);
            check("imm 0xFFFA sign-extends to -6", i.imm_sext, -6);
        });

        // Lecture 18: andi/ori zero-extend the immediate, addi sign-extends it.
        // decode() fills in both versions; the CPU picks the right one per instruction.
        //
        //   andi $t0, $t0, 0xFFFF = 0x3108FFFF   (opcode 12)
        //   addi $t0, $t0, -1     = 0x2108FFFF   (opcode 8)
        //   Same low 16 bits: 0xFFFF = 1111111111111111
        section("3. The immediate is both zero- and sign-extended", [] {
            Instruction andi = decode(0x3108FFFFu);
            check("0x3108FFFF is andi", andi.op, Op::Andi);
            check("andi: 0xFFFF zero-extended is 65535", andi.imm_zext, 0x0000FFFFu);
            check("andi: 0xFFFF sign-extended is -1", andi.imm_sext, -1);

            Instruction addi = decode(0x2108FFFFu);
            check("0x2108FFFF is addi", addi.op, Op::Addi);
            check("addi: 0xFFFF sign-extended is -1", addi.imm_sext, -1);
        });

        // Lecture 18, slide 8: add $8, $9, $10
        //
        //   0x012A4020 = 000000 01001 01010 01000 00000 100000
        //                opcode  rs    rt    rd  shamt  funct
        //                   0     9    10     8    0    0x20 = add
        section("4. R-type: add $t0, $t1, $t2 = 0x012A4020 (Lecture 18, slide 8)", [] {
            Instruction i = decode(0x012A4020u);
            check("op is add", i.op, Op::Add, "opcode 0 + funct 0x20 is add");
            check("format is R", i.format, Format::R);
            check("rs is 9 ($t1)", i.rs, 9);
            check("rt is 10 ($t2)", i.rt, 10);
            check("rd is 8 ($t0)", i.rd, 8);
            check("funct = bits 5..0 = 0x20", i.funct, 0x20);
            check("disassembles", disassemble(i), std::string("add $t0, $t1, $t2"));
        });

        // sll $t0, $t1, 4 (shifts read rt, and the amount comes from shamt)
        //
        //   0x00094100 = 000000 00000 01001 01000 00100 000000
        //                opcode  rs    rt    rd  shamt  funct
        //                   0     0     9     8    4    0x00 = sll
        section("5. R-type: sll $t0, $t1, 4 = 0x00094100", [] {
            Instruction i = decode(0x00094100u);
            check("op is sll", i.op, Op::Sll, "opcode 0 + funct 0x00 is sll");
            check("shamt = bits 10..6 = 4", i.shamt, 4);
            check("disassembles", disassemble(i), std::string("sll $t0, $t1, 4"));
        });

        // sllv / srlv: like sll / srl, but the amount is in a register (rs), not in shamt.
        // The value to shift is rt, same as sll. Assembly order is rd, rt, rs.
        //
        //   0x01285004 = 000000 01001 01000 01010 00000 000100
        //                opcode  rs    rt    rd   shamt funct
        //                   0     9     8    10     0   0x04 = sllv
        section("5b. Variable shifts: sllv $t2, $t0, $t1 = 0x01285004, srlv = 0x01285006", [] {
            Instruction l = decode(0x01285004u);
            check("sllv: op", l.op, Op::Sllv, "opcode 0 + funct 0x04 is sllv");
            check("sllv: format is R", l.format, Format::R);
            check("sllv: rs = 9 ($t1, the amount)", l.rs, 9);
            check("sllv: rt = 8 ($t0, the value)", l.rt, 8);
            check("sllv: rd = 10 ($t2)", l.rd, 10);
            check("sllv: disassembles as rd, rt, rs", disassemble(l), std::string("sllv $t2, $t0, $t1"));

            Instruction r = decode(0x01285006u);
            check("srlv: op", r.op, Op::Srlv, "opcode 0 + funct 0x06 is srlv");
            check("srlv: disassembles", disassemble(r), std::string("srlv $t2, $t0, $t1"));
        });

        // Lecture 19, Q5: j with target field 2 (jumps to address 2 * 4 = 8).
        //
        //   0x08000002 = 000010 00000000000000000000000010
        //                opcode target
        //                   2   2
        section("6. J-type: j 2 = 0x08000002 (Lecture 19, Q5)", [] {
            Instruction i = decode(0x08000002u);
            check("op is j", i.op, Op::J, "opcode 2 is j");
            check("format is J", i.format, Format::J);
            check("target = bits 25..0 = 2 (before the << 2)", i.target, 2u);
        });

        // Lecture 14, slide 15. All four are opcode 0; funct picks the instruction.
        //
        //   0x01090018 = 000000 01000 01001 00000 00000 011000
        //                opcode  rs    rt    rd   shamt funct
        //                   0     8     9     0     0   0x18 = mult
        section("6b. Multiply unit: mult $t0, $t1 = 0x01090018 (Lecture 14)", [] {
            Instruction i = decode(0x01090018u);
            check("op is mult", i.op, Op::Mult, "funct 0x18 is mult");
            check("format is R", i.format, Format::R);
            check("rs = 8 ($t0)", i.rs, 8);
            check("rt = 9 ($t1)", i.rt, 9);
            check("disassembles (no rd: the result goes to HI:LO)", disassemble(i),
                  std::string("mult $t0, $t1"));
        });

        section("6c. Multiply unit: multu $t0, $t1 = 0x01090019", [] {
            Instruction i = decode(0x01090019u);
            check("op is multu", i.op, Op::Multu, "funct 0x19 is multu");
            check("format is R", i.format, Format::R);
            check("disassembles", disassemble(i), std::string("multu $t0, $t1"));
        });

        //   0x00005010 = 000000 00000 00000 01010 00000 010000
        //                opcode  rs    rt    rd   shamt funct
        //                   0     0     0    10     0   0x10 = mfhi
        section("6d. Multiply unit: mfhi $t2 = 0x00005010, mflo $t3 = 0x00005812", [] {
            Instruction hi = decode(0x00005010u);
            check("mfhi: op", hi.op, Op::Mfhi, "funct 0x10 is mfhi");
            check("mfhi: format is R", hi.format, Format::R);
            check("mfhi: rd = 10 ($t2)", hi.rd, 10);
            check("mfhi: disassembles (only rd)", disassemble(hi), std::string("mfhi $t2"));

            Instruction lo = decode(0x00005812u);
            check("mflo: op", lo.op, Op::Mflo, "funct 0x12 is mflo");
            check("mflo: rd = 11 ($t3)", lo.rd, 11);
            check("mflo: disassembles", disassemble(lo), std::string("mflo $t3"));
        });

        //   0x0109001A = 000000 01000 01001 00000 00000 011010
        //                opcode  rs    rt    rd   shamt funct
        //                   0     8     9     0     0   0x1A = div
        section("6e. Divide: div $t0, $t1 = 0x0109001A, divu $t0, $t1 = 0x0109001B", [] {
            Instruction d = decode(0x0109001Au);
            check("div: op", d.op, Op::Div, "funct 0x1A is div");
            check("div: format is R", d.format, Format::R);
            check("div: rs = 8 ($t0)", d.rs, 8);
            check("div: rt = 9 ($t1)", d.rt, 9);
            check("div: disassembles (no rd, like mult)", disassemble(d), std::string("div $t0, $t1"));

            Instruction u = decode(0x0109001Bu);
            check("divu: op", u.op, Op::Divu, "funct 0x1B is divu");
            check("divu: disassembles", disassemble(u), std::string("divu $t0, $t1"));
        });

        // Opcode 63 is not a MIPS instruction.
        //
        //   0xFC000000 = 111111 00000000000000000000000000
        //                opcode = 63

        section("7. Bad input: opcode 63 = 0xFC000000", [] {
            Instruction i = decode(0xFC000000u);
            check("op is unknown", i.op, Op::Unknown);
            check("format is unknown too", i.format, Format::Unknown);
        });
    });
}
