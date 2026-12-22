#pragma once

#include "control.hpp"
#include "decode.hpp"
#include "memory.hpp"
#include "regfile.hpp"
#include "alu.hpp"

#include <cstdint>
#include <vector>

namespace mips {

// IF/ID
struct IfId {
    bool valid = false;
    std::uint32_t pc = 0;        // where the instruction was fetched from (for the trace)
    std::uint32_t pc_plus4 = 0;  // branches and jal need it later
    std::uint32_t word = 0;      // the raw instruction; ID decodes it
};

// ID/EX
// Carrying the whole decoded Instruction and ControlSignals is a simulator shortcut: real hardware
// carries only the fields and signals still needed. Keep the shortcut, but for each field below,
// write in a comment which later stage uses it.
struct IdEx {
    bool valid = false;
    std::uint32_t pc = 0;
    Instruction inst{};
    ControlSignals ctrl{};
    std::uint32_t rt_value = 0;
    std::uint32_t rs_value = 0;
};

struct ExMem {
    bool valid = false;
    std::uint32_t pc = 0;
    Instruction inst{};
    ControlSignals ctrl{};
    AluResult result{};
    std::uint32_t rt_value = 0;
};

// MEM/WB
struct MemWb {
    bool valid = false;
    std::uint32_t pc = 0;
    Instruction inst{};
    ControlSignals ctrl{};
    AluResult result{};
    std::uint32_t mem_data = 0;

};

// What the UI and the tests see after one clock cycle.
struct CycleTrace {
    // One instruction slot in the pipeline diagram.
    struct Slot {
        bool valid = false;  // false: bubble
        std::uint32_t pc = 0;
        std::uint32_t word = 0;
    };

    std::uint64_t cycle = 0;  // counts from 0
    // Which instruction was in each stage during this cycle.
    Slot if_stage, id_stage, ex_stage, mem_stage, wb_stage;

    bool stall = false;  // this cycle: ID held its instruction because of a lw (load-use)
    bool flush = false;  // this cycle: EX found a taken branch or a jump

    // TODO (milestone 2): forward_a / forward_b sources.
};

// 5-stage pipelined MIPS CPU. Each call to clock() advances every stage by one cycle.
// Runs the same programs as Cpu and must leave the same registers and memory behind.
class PipelineCpu {
public:
    explicit PipelineCpu(std::uint32_t mem_bytes = 64 * 1024);

    Memory& memory() { return mem_; }
    const Memory& memory() const { return mem_; }
    RegisterFile& regs() { return regs_; }
    const RegisterFile& regs() const { return regs_; }

    std::uint32_t pc() const { return pc_; }
    void set_pc(std::uint32_t pc) { pc_ = pc; }
    std::uint32_t hi() const { return hi_; }
    std::uint32_t lo() const { return lo_; }

    void load_program(std::uint32_t base, const std::vector<std::uint32_t>& words);

    // One clock cycle.
    CycleTrace clock();

    const IfId& if_id() const { return if_id_; }
    const IdEx& id_ex() const { return id_ex_; }
    const ExMem& ex_mem() const { return ex_mem_; }
    const MemWb& mem_wb() const { return mem_wb_; }

private:
    // Each stage reads only the pipeline register on its left (the value latched at the
    // last clock edge) and returns the value for the register on its right.
    IfId fetch();
    IdEx decode_stage(const IfId& in);
    ExMem execute(const IdEx& in);
    MemWb memory_stage(const ExMem& in);
    void write_back(const MemWb& in);

    Memory mem_;
    RegisterFile regs_;
    std::uint32_t pc_ = 0;
    std::uint32_t hi_ = 0;
    std::uint32_t lo_ = 0;
    std::uint64_t cycle_ = 0;
    bool redirect_ = false;
    std::uint32_t redirect_pc_ = 0;

    IfId if_id_;
    IdEx id_ex_;
    ExMem ex_mem_;
    MemWb mem_wb_;
};

}  // namespace mips
