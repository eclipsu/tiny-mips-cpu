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
// instruction, PipelineCpu for one cycle per instruction plus 4 to drain the pipeline.
// Then checks that every register, and each address in `addrs`, is the same.
static void matches_reference(const std::vector<std::uint32_t>& program,
                              const std::vector<std::uint32_t>& addrs = {}) {
    Cpu ref(1024);
    PipelineCpu pipe(1024);
    ref.load_program(0, program);
    pipe.load_program(0, program);

    for (std::size_t i = 0; i < program.size(); ++i) ref.step();
    for (std::size_t i = 0; i < program.size() + 4; ++i) pipe.clock();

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

        // TODO: shifts, lui, ori/andi (zero-extend), slt, mult/div + mfhi/mflo.
        // TODO: a bubble writes nothing (a bubble in WB must not touch $zero..$ra).
    });
}
