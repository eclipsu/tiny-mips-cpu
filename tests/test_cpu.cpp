// Single-cycle CPU tests: small hand-assembled programs, one step() at a time.
// Run with:  make cpu

#include "check.hpp"
#include "cpu.hpp"
#include "encode.hpp"
#include "names.hpp"

#include <stdexcept>

using namespace t;
using namespace mips;

// Register numbers used in the tests.
constexpr std::uint8_t kZero = 0, kT0 = 8, kT1 = 9, kT2 = 10, kT3 = 11, kRa = 31;

// Opcodes used in the tests.
constexpr std::uint8_t kOpBeq = 4, kOpBne = 5, kOpAddi = 8, kOpLw = 35, kOpSw = 43;
constexpr std::uint8_t kOpJ = 2, kOpJal = 3;
constexpr std::uint8_t kFunctAdd = 0x20;
constexpr std::uint8_t kFunctMult = 0x18, kFunctMultu = 0x19, kFunctMfhi = 0x10, kFunctMflo = 0x12;
constexpr std::uint8_t kFunctDiv = 0x1A, kFunctDivu = 0x1B;
constexpr std::uint8_t kFunctSllv = 0x04, kFunctSrlv = 0x06;

// sllv / srlv rd, rt, rs: shift rt by the low 5 bits of rs.
static std::uint32_t sllv(std::uint8_t rd, std::uint8_t rt, std::uint8_t rs) { return enc_r(kFunctSllv, rs, rt, rd); }
static std::uint32_t srlv(std::uint8_t rd, std::uint8_t rt, std::uint8_t rs) { return enc_r(kFunctSrlv, rs, rt, rd); }

// Multiply-unit encoders: mult/multu use rs and rt (rd = 0); mfhi/mflo use only rd.
static std::uint32_t mult(std::uint8_t rs, std::uint8_t rt) { return enc_r(kFunctMult, rs, rt, 0); }
static std::uint32_t multu(std::uint8_t rs, std::uint8_t rt) { return enc_r(kFunctMultu, rs, rt, 0); }
static std::uint32_t mfhi(std::uint8_t rd) { return enc_r(kFunctMfhi, 0, 0, rd); }
static std::uint32_t mflo(std::uint8_t rd) { return enc_r(kFunctMflo, 0, 0, rd); }
static std::uint32_t div_(std::uint8_t rs, std::uint8_t rt) { return enc_r(kFunctDiv, rs, rt, 0); }
static std::uint32_t divu_(std::uint8_t rs, std::uint8_t rt) { return enc_r(kFunctDivu, rs, rt, 0); }

int main() {
    return run("CPU", [] {
        section("1. load_program puts word i at base + 4*i", [] {
            Cpu cpu(1024);
            cpu.load_program(0x40, {0x11111111u, 0x22222222u});
            check("word 0 is at 0x40", cpu.memory().read32(0x40), 0x11111111u);
            check("word 1 is at 0x44", cpu.memory().read32(0x44), 0x22222222u);
            check("address 0 is untouched", cpu.memory().read32(0x00), 0u);
        });

        section("2. addi, add, sw, lw", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, 5),    // addi $t0, $zero, 5
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                enc_r(kFunctAdd, kT0, kT1, kT2),  // add  $t2, $t0, $t1
                enc_i(kOpSw, kZero, kT2, 0x100),  // sw   $t2, 0x100($zero)
                enc_i(kOpLw, kZero, kT3, 0x100),  // lw   $t3, 0x100($zero)
            });
            for (int i = 0; i < 5; ++i) cpu.step();

            check("$t0 = 5", cpu.regs().read(kT0), 5u);
            check("$t1 = 7", cpu.regs().read(kT1), 7u);
            check("$t2 = $t0 + $t1 = 12", cpu.regs().read(kT2), 12u);
            check("sw stored 12 at 0x100", cpu.memory().read32(0x100), 12u);
            check("lw loaded 12 into $t3", cpu.regs().read(kT3), 12u);
            check("PC is 20 after 5 instructions", cpu.pc(), 20u);
        });

        section("3. Writes to $zero are ignored", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {enc_i(kOpAddi, kZero, kZero, 5)});  // addi $zero, $zero, 5
            cpu.step();
            check("$zero is still 0", cpu.regs().read(kZero), 0u);
        });

        // beq with offset 1 at address 0 targets (0 + 4) + 1*4 = 8, skipping the instruction at 4.
        section("4. beq taken skips an instruction", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpBeq, kZero, kZero, 1),  // beq $zero, $zero, +1
                enc_i(kOpAddi, kZero, kT0, 99),  // skipped
                enc_i(kOpAddi, kZero, kT1, 1),   // addi $t1, $zero, 1
            });
            StepTrace tr = cpu.step();
            check("branch is taken", tr.branch_taken, true);
            check("next PC = (0 + 4) + 1*4 = 8", tr.next_pc, 8u);
            cpu.step();
            check("the skipped addi did not run", cpu.regs().read(kT0), 0u);
            check("the addi at 8 ran", cpu.regs().read(kT1), 1u);
        });

        // Lecture 19, Q6: bne at 0x54 with offset -6 targets (0x54 + 4) - 6*4 = 0x40.
        section("5. bne backward (Lecture 19, Q6)", [] {
            Cpu cpu(1024);
            cpu.set_pc(0x54);
            cpu.memory().write32(0x54, enc_i(kOpBne, kT1, kZero, -6));
            cpu.regs().write(kT1, 1);  // $t1 != $zero
            StepTrace tr = cpu.step();
            check("$t1 != $zero, so branch is taken", tr.branch_taken, true);
            check("PC = 0x58 - 24 = 0x40", cpu.pc(), 0x40u);
        });

        section("6. bne not taken falls through", [] {
            Cpu cpu(1024);
            cpu.set_pc(0x20);
            cpu.memory().write32(0x20, enc_i(kOpBne, kT1, kZero, -6));
            cpu.regs().write(kT1, 0);  // equal
            StepTrace tr = cpu.step();
            check("$t1 == $zero, so branch is not taken", tr.branch_taken, false);
            check("PC = 0x20 + 4", cpu.pc(), 0x24u);
        });

        // j to 0x10 stores target field 4 (0x10 / 4).
        section("7. j and jal", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {enc_j(kOpJ, 4)});
            cpu.step();
            check("j 4 sets PC to 4 << 2 = 0x10", cpu.pc(), 0x10u);

            Cpu cpu2(1024);
            cpu2.load_program(0, {enc_j(kOpJal, 4)});
            cpu2.step();
            check("jal 4 sets PC to 0x10", cpu2.pc(), 0x10u);
            check("jal saves PC + 4 = 4 in $ra", cpu2.regs().read(kRa), 4u);
        });

        section("8. StepTrace shows what happened inside the datapath (add $t2, $t0, $t1)", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 3);
            cpu.regs().write(kT1, 4);
            cpu.load_program(0, {enc_r(kFunctAdd, kT0, kT1, kT2)});
            StepTrace tr = cpu.step();
            check("decoded op is add", tr.inst.op, Op::Add);
            check("RegWrite is on", tr.ctrl.reg_write, true);
            check("Read data 1 = $t0 = 3", tr.rs_value, 3u);
            check("Read data 2 = $t1 = 4", tr.rt_value, 4u);
            check("ALU result = 7", tr.alu_result, 7u);
            check("a register was written", tr.reg_written, true);
            check("it was $t2 (10)", tr.reg_dest, kT2);
            check("with the value 7", tr.reg_value, 7u);
        });

        section("9. An unsupported instruction throws", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {enc_i(63, 0, 0, 0)});
            expect_throws<std::runtime_error>("opcode 63 throws", "std::runtime_error",
                                              [&] { cpu.step(); });
        });

        // ---------- Multiply unit (Lecture 14, slide 15) ----------

        section("10. HI and LO start at 0", [] {
            Cpu cpu(1024);
            check("HI = 0", cpu.hi(), 0u);
            check("LO = 0", cpu.lo(), 0u);
        });

        section("11. mfhi / mflo copy HI and LO into rd", [] {
            Cpu cpu(1024);
            cpu.set_hi(0x11112222u);
            cpu.set_lo(0x33334444u);
            cpu.load_program(0, {mfhi(kT2), mflo(kT3)});
            cpu.step();
            cpu.step();
            check("mfhi $t2: $t2 = HI", cpu.regs().read(kT2), 0x11112222u);
            check("mflo $t3: $t3 = LO", cpu.regs().read(kT3), 0x33334444u);
            check("HI is unchanged (mfhi only reads it)", cpu.hi(), 0x11112222u);
            check("PC = 8", cpu.pc(), 8u);
        });

        section("12. multu, then mflo: 6 x 7 = 42", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, 6),  // addi $t0, $zero, 6
                enc_i(kOpAddi, kZero, kT1, 7),  // addi $t1, $zero, 7
                multu(kT0, kT1),                // multu $t0, $t1
                mflo(kT2),                      // mflo $t2
                mfhi(kT3),                      // mfhi $t3
            });
            for (int i = 0; i < 5; ++i) cpu.step();
            check("LO = 42", cpu.lo(), 42u);
            check("HI = 0", cpu.hi(), 0u);
            check("mflo $t2 = 42", cpu.regs().read(kT2), 42u);
            check("mfhi $t3 = 0", cpu.regs().read(kT3), 0u);
        });

        section("13. multu with a 64-bit result: 0xFFFFFFFF x 0xFFFFFFFF", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 0xFFFFFFFFu);
            cpu.regs().write(kT1, 0xFFFFFFFFu);
            cpu.load_program(0, {multu(kT0, kT1), mfhi(kT2), mflo(kT3)});
            for (int i = 0; i < 3; ++i) cpu.step();
            check("$t2 = HI = 0xFFFFFFFE", cpu.regs().read(kT2), 0xFFFFFFFEu,
                  "if this is wrong but section 12 passes, check the carry in refined_mul_step");
            check("$t3 = LO = 0x00000001", cpu.regs().read(kT3), 0x00000001u);
        });

        section("14. mult is signed, multu is not (same bits, -1 x 2)", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 0xFFFFFFFFu);  // -1 signed, 4294967295 unsigned
            cpu.regs().write(kT1, 2u);
            cpu.load_program(0, {mult(kT0, kT1)});
            cpu.step();
            check("mult:  HI = 0xFFFFFFFF (sign of -2)", cpu.hi(), 0xFFFFFFFFu);
            check("mult:  LO = 0xFFFFFFFE", cpu.lo(), 0xFFFFFFFEu);

            Cpu cpu2(1024);
            cpu2.regs().write(kT0, 0xFFFFFFFFu);
            cpu2.regs().write(kT1, 2u);
            cpu2.load_program(0, {multu(kT0, kT1)});
            cpu2.step();
            check("multu: HI = 1", cpu2.hi(), 1u);
            check("multu: LO = 0xFFFFFFFE", cpu2.lo(), 0xFFFFFFFEu);
        });

        section("15. mult does not write any general register", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 3);
            cpu.regs().write(kT1, 5);
            cpu.load_program(0, {mult(kT0, kT1)});
            StepTrace tr = cpu.step();
            check("no register written", tr.reg_written, false);
            check("$t0 unchanged", cpu.regs().read(kT0), 3u);
            check("$t1 unchanged", cpu.regs().read(kT1), 5u);
            check("$zero still 0 (rd field is 0)", cpu.regs().read(kZero), 0u);
            check("LO = 15", cpu.lo(), 15u);
        });

        section("16. StepTrace shows HI/LO (mult $t0, $t1 with 3 x 5)", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 3);
            cpu.regs().write(kT1, 5);
            cpu.load_program(0, {mult(kT0, kT1)});
            StepTrace tr = cpu.step();
            check("decoded op is mult", tr.inst.op, Op::Mult);
            check("HiLoWrite is on", tr.ctrl.hilo_write, true);
            check("trace: HI:LO was written", tr.hilo_written, true);
            check("trace: HI = 0", tr.hi, 0u);
            check("trace: LO = 15", tr.lo, 15u);
            check("Read data 1 = 3", tr.rs_value, 3u);
            check("Read data 2 = 5", tr.rt_value, 5u);
        });

        section("17. mfhi to $zero is ignored", [] {
            Cpu cpu(1024);
            cpu.set_hi(99);
            cpu.load_program(0, {mfhi(kZero)});
            cpu.step();
            check("$zero is still 0", cpu.regs().read(kZero), 0u);
        });

        section("18. Newer mult overwrites HI and LO", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 0xFFFFFFFFu);
            cpu.regs().write(kT1, 0xFFFFFFFFu);
            cpu.regs().write(kT2, 2);
            cpu.regs().write(kT3, 3);
            cpu.load_program(0, {multu(kT0, kT1), multu(kT2, kT3)});
            cpu.step();
            cpu.step();
            check("HI = 0 (old 0xFFFFFFFE is gone)", cpu.hi(), 0u);
            check("LO = 6", cpu.lo(), 6u);
        });

        // ---------- Divide (same HI/LO unit) ----------

        section("19. divu, then mflo / mfhi: 100 / 7 = 14 remainder 2", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, 100),  // addi $t0, $zero, 100
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                divu_(kT0, kT1),                  // divu $t0, $t1
                mflo(kT2),                        // mflo $t2   quotient
                mfhi(kT3),                        // mfhi $t3   remainder
            });
            for (int i = 0; i < 5; ++i) cpu.step();
            check("LO = quotient 14", cpu.lo(), 14u, "LO gets the quotient, HI the remainder (not the other way)");
            check("HI = remainder 2", cpu.hi(), 2u);
            check("mflo $t2 = 14", cpu.regs().read(kT2), 14u);
            check("mfhi $t3 = 2", cpu.regs().read(kT3), 2u);
        });

        section("20. div is signed, divu is not (same bits, -7 / 2)", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, static_cast<std::uint32_t>(-7));
            cpu.regs().write(kT1, 2u);
            cpu.load_program(0, {div_(kT0, kT1)});
            cpu.step();
            check("div:  LO = -3", cpu.lo(), static_cast<std::uint32_t>(-3));
            check("div:  HI = -1", cpu.hi(), static_cast<std::uint32_t>(-1));

            Cpu cpu2(1024);
            cpu2.regs().write(kT0, static_cast<std::uint32_t>(-7));
            cpu2.regs().write(kT1, 2u);
            cpu2.load_program(0, {divu_(kT0, kT1)});
            cpu2.step();
            check("divu: LO = 0x7FFFFFFC", cpu2.lo(), 0x7FFFFFFCu);
            check("divu: HI = 1", cpu2.hi(), 1u);
        });

        section("21. div writes no general register; trace shows HI/LO", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 17);
            cpu.regs().write(kT1, 5);
            cpu.load_program(0, {div_(kT0, kT1)});
            StepTrace tr = cpu.step();
            check("decoded op is div", tr.inst.op, Op::Div);
            check("no register written", tr.reg_written, false);
            check("trace: HI:LO was written", tr.hilo_written, true);
            check("trace: LO = 3", tr.lo, 3u);
            check("trace: HI = 2", tr.hi, 2u);
            check("PC = 4", cpu.pc(), 4u);
        });

        section("22. Divide by 0 does not crash the emulator", [] {
            Cpu cpu(1024);
            cpu.regs().write(kT0, 42);
            cpu.load_program(0, {divu_(kT0, kZero), div_(kT0, kZero)});
            cpu.step();
            cpu.step();
            check("both steps ran: PC = 8", cpu.pc(), 8u,
                  "MIPS does not trap on / 0; never use C++ / or % with a 0 divisor");
        });

        section("23. sllv / srlv shift rt by the amount in rs", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, -16),  // $t0 = 0xFFFFFFF0
                enc_i(kOpAddi, kZero, kT1, 4),    // $t1 = 4
                sllv(kT2, kT0, kT1),              // $t2 = $t0 << 4
                srlv(kT3, kT0, kT1),              // $t3 = $t0 >> 4 (logical)
            });
            for (int i = 0; i < 4; ++i) cpu.step();
            check("sllv: 0xFFFFFFF0 << 4 = 0xFFFFFF00", cpu.regs().read(kT2), 0xFFFFFF00u);
            check("srlv: 0xFFFFFFF0 >> 4 = 0x0FFFFFFF (zeros come in, not the sign)",
                  cpu.regs().read(kT3), 0x0FFFFFFFu);
            check("rs is only read, not changed", cpu.regs().read(kT1), 4u);
        });

        section("24. Only the low 5 bits of rs count (36 shifts by 4)", [] {
            Cpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, 1),
                enc_i(kOpAddi, kZero, kT1, 36),   // 36 = 0b100100, low 5 bits = 4
                sllv(kT2, kT0, kT1),
                srlv(kT3, kT2, kT1),
            });
            for (int i = 0; i < 4; ++i) cpu.step();
            check("1 << 36 is 1 << 4 = 16", cpu.regs().read(kT2), 16u, "use rs & 31, like the hardware");
            check("16 >> 36 is 16 >> 4 = 1", cpu.regs().read(kT3), 1u);
        });
    });
}
