// Pipelined CPU tests. Run with:  make pipeline
//
// The single-cycle Cpu is the reference model: a program must leave the same registers and
// memory behind on both CPUs. Milestone 1 has no hazard handling, so dependent instructions
// are separated by nops by hand.

#include "check.hpp"
#include "cpu.hpp"
#include "encode.hpp"
#include "names.hpp"
#include "pipeline.hpp"

#include <string>
#include <vector>

using namespace t;
using namespace mips;

constexpr std::uint8_t kZero = 0, kT0 = 8, kT1 = 9, kT2 = 10, kT3 = 11;
constexpr std::uint8_t kOpAddi = 8, kOpLw = 35, kOpSw = 43;
constexpr std::uint8_t kFunctAdd = 0x20;
constexpr std::uint32_t kNop = 0;  // sll $zero, $zero, 0

// Runs a straight-line program (no branches or jumps) on both CPUs: Cpu for one step per
// instruction, PipelineCpu for one cycle per instruction plus 4 to drain the pipeline, plus
// `stalls` extra cycles for each bubble the hazard unit inserts.
// Then checks that every register, and each address in `addrs`, is the same.
static void matches_reference(const std::vector<std::uint32_t>& program,
                              const std::vector<std::uint32_t>& addrs = {},
                              std::size_t stalls = 0) {
    Cpu ref(1024);
    PipelineCpu pipe(1024);
    ref.load_program(0, program);
    pipe.load_program(0, program);

    for (std::size_t i = 0; i < program.size(); ++i) ref.step();
    for (std::size_t i = 0; i < program.size() + 4 + stalls; ++i) pipe.clock();

    for (std::uint8_t r = 1; r < 32; ++r) {
        check("$" + std::to_string(r) + " matches Cpu", pipe.regs().read(r), ref.regs().read(r));
    }
    for (std::uint32_t a : addrs) {
        check("memory at " + hex(a, 8) + " matches Cpu", pipe.memory().read32(a),
              ref.memory().read32(a));
    }
    check("HI matches Cpu", pipe.hi(), ref.hi());
    check("LO matches Cpu", pipe.lo(), ref.lo());
}

// Like matches_reference, for programs with branches and jumps. Cpu steps until its PC reaches
// the end of the program. PipelineCpu gets 3 cycles per instruction Cpu ran (each one costs at
// most 1 cycle plus 2 for a flush) plus 4 to drain; past the end, memory is zeros, i.e. nops.
static void matches_reference_branching(const std::vector<std::uint32_t>& program,
                                        const std::vector<std::uint32_t>& addrs = {}) {
    Cpu ref(4096);
    PipelineCpu pipe(4096);
    ref.load_program(0, program);
    pipe.load_program(0, program);

    const std::uint32_t end = static_cast<std::uint32_t>(4 * program.size());
    std::size_t steps = 0;
    while (ref.pc() != end && steps < 1000) {
        ref.step();
        ++steps;
    }
    check("Cpu reached the end of the program", ref.pc(), end);
    for (std::size_t i = 0; i < 3 * steps + 4; ++i) pipe.clock();

    for (std::uint8_t r = 1; r < 32; ++r) {
        check("$" + std::to_string(r) + " matches Cpu", pipe.regs().read(r), ref.regs().read(r));
    }
    for (std::uint32_t a : addrs) {
        check("memory at " + hex(a, 8) + " matches Cpu", pipe.memory().read32(a),
              ref.memory().read32(a));
    }
}

int main() {
    return run("Pipeline", [] {
        section("1. Instructions move one stage per cycle", [] {
            PipelineCpu cpu(1024);
            cpu.load_program(0, {enc_i(kOpAddi, kZero, kT0, 5), kNop, kNop, kNop, kNop});

            CycleTrace c0 = cpu.clock();
            check("cycle 0: addi is in IF", c0.if_stage.pc, 0u);
            check("cycle 0: ID is a bubble", c0.id_stage.valid, false);

            cpu.clock();
            CycleTrace c2 = cpu.clock();
            check("cycle 2: addi is in EX", c2.ex_stage.pc, 0u);
            check("cycle 2: EX is valid", c2.ex_stage.valid, true);
            check("cycle 2: the instruction at 0x8 is in IF", c2.if_stage.pc, 8u);
        });

        section("2. A result is written in WB, on the 5th cycle", [] {
            PipelineCpu cpu(1024);
            cpu.load_program(0, {enc_i(kOpAddi, kZero, kT0, 5), kNop, kNop, kNop, kNop});

            for (int i = 0; i < 4; ++i) cpu.clock();
            check("after 4 cycles, $t0 is still 0", cpu.regs().read(kT0), 0u,
                  "the write must wait for WB; it should not happen in EX or MEM");
            cpu.clock();
            check("after 5 cycles, $t0 = 5", cpu.regs().read(kT0), 5u);
        });

        section("3. addi, add, sw, lw with nops between dependent instructions", [] {
            // TODO: 3 nops always works. Once you've answered the question in
            // PipelineCpu::clock(), how many are really needed? Add a section that proves it.
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, 5),    // addi $t0, $zero, 5
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                kNop, kNop, kNop,
                enc_r(kFunctAdd, kT0, kT1, kT2),  // add  $t2, $t0, $t1
                kNop, kNop, kNop,
                enc_i(kOpSw, kZero, kT2, 0x100),  // sw   $t2, 0x100($zero)
                enc_i(kOpLw, kZero, kT3, 0x100),  // lw   $t3, 0x100($zero)
            }, {0x100});
        });

        section("4. Two nops are enough (WB writes before ID reads in the same cycle)", [] {
            // addi writes $t1 in WB in the same cycle that add reads it in ID. That works
            // because clock() runs write_back() before decode_stage(): the register file is
            // written in the first half of the cycle and read in the second half.
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, 5),    // addi $t0, $zero, 5
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                kNop, kNop,
                enc_r(kFunctAdd, kT0, kT1, kT2),  // add  $t2, $t0, $t1
                kNop, kNop,
                enc_i(kOpSw, kZero, kT2, 0x100),  // sw   $t2, 0x100($zero)
                enc_i(kOpLw, kZero, kT3, 0x100),  // lw   $t3, 0x100($zero)
            }, {0x100});
        });

        section("5. Forwarding: add right after addi, no nops", [] {
            // Milestone 2. Without forwarding, add reads $t0 and $t1 in ID before the
            // addi instructions have written them in WB.
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, 5),    // addi $t0, $zero, 5
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                enc_r(kFunctAdd, kT0, kT1, kT2),  // add  $t2, $t0, $t1
            });
        });

        section("6. Forwarding: sw stores a value computed right before it", [] {
            // sw reads $t2 as its store data (rt), not as an ALU input. The forwarded
            // value must reach MEM too, not only the ALU.
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, 5),    // addi $t0, $zero, 5
                enc_i(kOpAddi, kZero, kT1, 7),    // addi $t1, $zero, 7
                enc_r(kFunctAdd, kT0, kT1, kT2),  // add  $t2, $t0, $t1
                enc_i(kOpSw, kZero, kT2, 0x100),  // sw   $t2, 0x100($zero)
            }, {0x100});
        });

        section("7. Load-use: add right after lw stalls one cycle", [] {
            // lw has its data only at the end of MEM, too late to forward into add's EX in
            // the same cycle. The hazard unit holds add in ID for one cycle (1 stall), then
            // forwards lw's data from MEM/WB.
            matches_reference({
                enc_i(kOpAddi, kZero, kT2, 12),   // addi $t2, $zero, 12
                enc_i(kOpSw, kZero, kT2, 0x100),  // sw   $t2, 0x100($zero)
                enc_i(kOpLw, kZero, kT0, 0x100),  // lw   $t0, 0x100($zero)
                enc_r(kFunctAdd, kT0, kT0, kT1),  // add  $t1, $t0, $t0   (needs the stall)
            }, {0x100}, /*stalls=*/1);
        });

        section("8. Load-use stall: add waits in ID, a bubble goes into EX", [] {
            PipelineCpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpLw, kZero, kT0, 0x100),  // 0x0: lw  $t0, 0x100($zero)
                enc_r(kFunctAdd, kT0, kT0, kT1),  // 0x4: add $t1, $t0, $t0
                kNop, kNop, kNop, kNop,
            });
            cpu.clock();                    // cycle 0: lw in IF
            cpu.clock();                    // cycle 1: lw in ID, add in IF
            CycleTrace c2 = cpu.clock();    // cycle 2: lw in EX, add in ID -> stall
            check("cycle 2: add is in ID", c2.id_stage.pc, 4u);
            CycleTrace c3 = cpu.clock();    // cycle 3: add still in ID, bubble in EX
            check("cycle 3: add is still in ID", c3.id_stage.pc, 4u);
            check("cycle 3: EX holds a bubble", c3.ex_stage.valid, false);
            check("cycle 3: lw moved on to MEM", c3.mem_stage.pc, 0u);
        });

        section("9. Forwarding from mfhi / mflo, right after mult", [] {
            // mfhi and mflo read HI/LO in EX, so their result can be forwarded like an ALU result.
            constexpr std::uint8_t kFunctMult = 0x18, kFunctMfhi = 0x10, kFunctMflo = 0x12;
            constexpr std::uint8_t kS0 = 16;
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, -3),           // addi $t0, $zero, -3
                enc_i(kOpAddi, kZero, kT1, 7),            // addi $t1, $zero, 7
                enc_r(kFunctMult, kT0, kT1, 0),           // mult $t0, $t1      HI:LO = -21
                enc_r(kFunctMflo, 0, 0, kT2),             // mflo $t2
                enc_r(kFunctMfhi, 0, 0, kT3),             // mfhi $t3
                enc_r(kFunctAdd, kT2, kT3, kS0),          // add  $s0, $t2, $t3  (both forwarded)
            });
        });

        constexpr std::uint8_t kOpJ = 2, kOpJal = 3, kOpBeq = 4, kOpBne = 5;
        constexpr std::uint8_t kFunctJr = 0x08, kRa = 31;

        section("10. beq taken flushes the 2 instructions behind it; bne not taken does not", [] {
            matches_reference_branching({
                enc_i(kOpAddi, kZero, kT0, 1),    // 0x00: addi $t0, $zero, 1
                enc_i(kOpAddi, kZero, kT1, 1),    // 0x04: addi $t1, $zero, 1
                enc_i(kOpBeq, kT0, kT1, 2),       // 0x08: beq  $t0, $t1, 0x14   (taken)
                enc_i(kOpAddi, kZero, kT2, 99),   // 0x0C: addi $t2, $zero, 99   (flushed)
                enc_i(kOpAddi, kZero, kT3, 99),   // 0x10: addi $t3, $zero, 99   (flushed)
                enc_i(kOpBne, kT0, kT1, 1),       // 0x14: bne  $t0, $t1, 0x1C   (not taken)
                enc_i(kOpAddi, kT2, kT2, 3),      // 0x18: addi $t2, $t2, 3      (runs)
            });
        });

        section("11. A taken branch costs 2 bubbles", [] {
            PipelineCpu cpu(1024);
            cpu.load_program(0, {
                enc_i(kOpBeq, kZero, kZero, 3),   // 0x00: beq $zero, $zero, 0x10
                kNop, kNop, kNop, kNop, kNop, kNop,
            });
            cpu.clock();                   // cycle 0: beq in IF
            cpu.clock();                   // cycle 1: beq in ID
            cpu.clock();                   // cycle 2: beq in EX -> taken, flush
            CycleTrace c3 = cpu.clock();
            check("cycle 3: IF fetches the target", c3.if_stage.pc, 0x10u);
            check("cycle 3: ID is a bubble", c3.id_stage.valid, false);
            check("cycle 3: EX is a bubble", c3.ex_stage.valid, false);
            check("cycle 3: beq is in MEM", c3.mem_stage.pc, 0u);
            CycleTrace c4 = cpu.clock();
            check("cycle 4: the target moved to ID (no second redirect)", c4.id_stage.pc, 0x10u);
            check("cycle 4: IF fetches target + 4", c4.if_stage.pc, 0x14u);
        });

        section("12. Loop: sum 5+4+3+2+1 with bne going backwards", [] {
            matches_reference_branching({
                enc_i(kOpAddi, kZero, kT0, 5),    // 0x00: addi $t0, $zero, 5    counter
                enc_i(kOpAddi, kZero, kT2, 0),    // 0x04: addi $t2, $zero, 0    sum
                enc_r(kFunctAdd, kT2, kT0, kT2),  // 0x08: add  $t2, $t2, $t0    loop:
                enc_i(kOpAddi, kT0, kT0, -1),     // 0x0C: addi $t0, $t0, -1
                enc_i(kOpBne, kT0, kZero, -3),    // 0x10: bne  $t0, $zero, loop (needs forwarding)
                enc_i(kOpSw, kZero, kT2, 0x100),  // 0x14: sw   $t2, 0x100($zero)
            }, {0x100});
        });

        section("13. jal / jr call and return; j skips over code", [] {
            matches_reference_branching({
                enc_j(kOpJal, 0x10 / 4),          // 0x00: jal  func          $ra = 0x04
                enc_i(kOpAddi, kZero, kT1, 2),    // 0x04: addi $t1, $zero, 2  (after return)
                enc_j(kOpJ, 0x1C / 4),            // 0x08: j    end
                enc_i(kOpAddi, kZero, kT2, 99),   // 0x0C: addi $t2, $zero, 99 (skipped)
                enc_i(kOpAddi, kZero, kT0, 5),    // 0x10: func: addi $t0, $zero, 5
                enc_r(kFunctJr, kRa, 0, 0),       // 0x14: jr   $ra
                enc_i(kOpAddi, kZero, kT3, 99),   // 0x18: addi $t3, $zero, 99 (never runs)
            });
        });

        section("14. The trace reports stalls and flushes (for the UI)", [] {
            PipelineCpu stall_cpu(1024);
            stall_cpu.load_program(0, {
                enc_i(kOpLw, kZero, kT0, 0x100),  // 0x0: lw  $t0, 0x100($zero)
                enc_r(kFunctAdd, kT0, kT0, kT1),  // 0x4: add $t1, $t0, $t0
                kNop, kNop, kNop, kNop,
            });
            CycleTrace s0 = stall_cpu.clock();
            CycleTrace s1 = stall_cpu.clock();
            CycleTrace s2 = stall_cpu.clock();  // lw in EX, add in ID
            CycleTrace s3 = stall_cpu.clock();
            check("no stall in cycle 0", s0.stall, false);
            check("no stall in cycle 1", s1.stall, false);
            check("cycle 2: stall (lw in EX, add needs $t0)", s2.stall, true);
            check("cycle 3: no stall any more", s3.stall, false);

            PipelineCpu flush_cpu(1024);
            flush_cpu.load_program(0, {
                enc_i(kOpBeq, kZero, kZero, 3),   // 0x0: beq $zero, $zero, 0x10
                kNop, kNop, kNop, kNop, kNop, kNop,
            });
            CycleTrace f0 = flush_cpu.clock();
            CycleTrace f1 = flush_cpu.clock();
            CycleTrace f2 = flush_cpu.clock();  // beq in EX: taken
            CycleTrace f3 = flush_cpu.clock();
            check("no flush in cycle 0", f0.flush, false);
            check("no flush in cycle 1", f1.flush, false);
            check("cycle 2: flush (beq taken in EX)", f2.flush, true);
            check("cycle 3: no flush any more", f3.flush, false);
        });

        section("15. sllv / srlv: the amount (rs) and the value (rt) are both forwarded", [] {
            constexpr std::uint8_t kSllv = 0x04, kSrlv = 0x06;
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, -16),   // $t0 = 0xFFFFFFF0
                enc_i(kOpAddi, kZero, kT1, 4),     // $t1 = 4: the amount, forwarded from EX/MEM
                enc_r(kSllv, kT1, kT0, kT2),       // sllv $t2, $t0, $t1
                enc_r(kSrlv, kT1, kT2, kT3),       // srlv $t3, $t2, $t1: value forwarded too
            });
        });

        section("16. Load-use on the shift amount stalls one cycle", [] {
            constexpr std::uint8_t kSllv = 0x04;
            matches_reference({
                enc_i(kOpAddi, kZero, kT0, 1),
                enc_i(kOpAddi, kZero, kT1, 8),
                enc_i(kOpSw, kZero, kT1, 256),     // mem[0x100] = 8
                enc_i(kOpLw, kZero, kT1, 256),     // $t1 = 8, from memory
                enc_r(kSllv, kT1, kT0, kT2),       // needs $t1 right away: stall
            }, {256}, 1);

            PipelineCpu pipe(1024);
            pipe.load_program(0, {
                enc_i(kOpAddi, kZero, kT0, 1),
                enc_i(kOpAddi, kZero, kT1, 8),
                enc_i(kOpSw, kZero, kT1, 256),
                enc_i(kOpLw, kZero, kT1, 256),
                enc_r(kSllv, kT1, kT0, kT2),
            });
            for (int i = 0; i < 5 + 4 + 1; ++i) pipe.clock();
            check("$t2 = 1 << 8 = 256", pipe.regs().read(kT2), 256u);
        });

        // TODO: shifts, lui, ori/andi (zero-extend), slt, mult/div + mfhi/mflo.
        // TODO: a bubble writes nothing (a bubble in WB must not touch $zero..$ra).
    });
}
