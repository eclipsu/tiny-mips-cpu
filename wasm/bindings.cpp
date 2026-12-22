// JavaScript bindings for the emulator core (Emscripten embind).
// The web UI calls these; every result is computed here in C++.
// Built by web/scripts/build-wasm.sh.

#include "control.hpp"
#include "cpu.hpp"
#include "decode.hpp"
#include "divider.hpp"
#include "multiplier.hpp"
#include "pipeline.hpp"
#include "regfile.hpp"

#include <emscripten/bind.h>

#include <cstdint>
#include <exception>
#include <string>
#include <vector>

namespace {

// Plain copy of mips::Instruction with the enums turned into strings,
// so JavaScript gets one flat object per decoded word.
struct DecodedWord {
    std::uint32_t raw = 0;
    std::string format;     // "R", "I", "J" or "Unknown"
    int op = 0;             // position in mips::Op (0 = Unknown)
    std::string mnemonic;   // mips::mnemonic(op)
    std::uint32_t opcode = 0;
    std::uint32_t rs = 0;
    std::uint32_t rt = 0;
    std::uint32_t rd = 0;
    std::uint32_t shamt = 0;
    std::uint32_t funct = 0;
    std::int32_t imm_sext = 0;
    std::uint32_t imm_zext = 0;
    std::uint32_t target = 0;
    std::string disassembly;  // mips::disassemble(inst)
};

std::string format_name(mips::Format f) {
    switch (f) {
        case mips::Format::R: return "R";
        case mips::Format::I: return "I";
        case mips::Format::J: return "J";
        case mips::Format::Unknown: return "Unknown";
    }
    return "Unknown";
}

DecodedWord decode_word(std::uint32_t word) {
    const mips::Instruction i = mips::decode(word);
    DecodedWord d;
    d.raw = i.raw;
    d.format = format_name(i.format);
    d.op = static_cast<int>(i.op);
    d.mnemonic = mips::mnemonic(i.op);
    d.opcode = i.opcode;
    d.rs = i.rs;
    d.rt = i.rt;
    d.rd = i.rd;
    d.shamt = i.shamt;
    d.funct = i.funct;
    d.imm_sext = i.imm_sext;
    d.imm_zext = i.imm_zext;
    d.target = i.target;
    d.disassembly = mips::disassemble(i);
    return d;
}

std::string register_name(std::uint32_t reg) {
    return reg < mips::RegisterFile::kCount
               ? mips::RegisterFile::name(static_cast<std::uint8_t>(reg))
               : std::string{};
}

std::string alu_op_name(mips::AluOp op) {
    switch (op) {
        case mips::AluOp::Add: return "add";
        case mips::AluOp::Sub: return "sub";
        case mips::AluOp::And: return "and";
        case mips::AluOp::Or: return "or";
        case mips::AluOp::Xor: return "xor";
        case mips::AluOp::Nor: return "nor";
        case mips::AluOp::Slt: return "slt";
        case mips::AluOp::Sltu: return "sltu";
        case mips::AluOp::Sll: return "sll";
        case mips::AluOp::Srl: return "srl";
        case mips::AluOp::Sra: return "sra";
        case mips::AluOp::Lui: return "lui";
    }
    return "add";
}

// mips::ControlSignals with the ALU operation as a string.
struct Control {
    bool reg_dst = false;
    bool alu_src = false;
    bool mem_read = false;
    bool mem_write = false;
    bool mem_to_reg = false;
    bool reg_write = false;
    bool branch = false;
    bool jump = false;
    bool jump_reg = false;
    bool link = false;
    bool hilo_write = false;
    bool from_hi = false;
    bool from_lo = false;
    std::string alu_op;
};

Control to_control(const mips::ControlSignals& c) {
    Control out;
    out.reg_dst = c.reg_dst;
    out.alu_src = c.alu_src;
    out.mem_read = c.mem_read;
    out.mem_write = c.mem_write;
    out.mem_to_reg = c.mem_to_reg;
    out.reg_write = c.reg_write;
    out.branch = c.branch;
    out.jump = c.jump;
    out.jump_reg = c.jump_reg;
    out.link = c.link;
    out.hilo_write = c.hilo_write;
    out.from_hi = c.from_hi;
    out.from_lo = c.from_lo;
    out.alu_op = alu_op_name(c.alu_op);
    return out;
}

// mips::control_for(decode(word)).op
Control control_word(std::uint32_t word) {
    return to_control(mips::control_for(mips::decode(word).op));
}

// Flat copy of mips::StepTrace. `error` is set when step() threw.
struct Trace {
    std::uint32_t fetched = 0;  // word at the PC before step(), read by the bindings
    std::uint32_t pc = 0;
    std::uint32_t raw = 0;
    Control ctrl;
    std::uint32_t rs_value = 0;
    std::uint32_t rt_value = 0;
    std::uint32_t alu_a = 0;
    std::uint32_t alu_b = 0;
    std::uint32_t alu_result = 0;
    bool alu_zero = false;
    bool mem_read = false;
    bool mem_write = false;
    std::uint32_t mem_addr = 0;
    std::uint32_t mem_data = 0;
    bool reg_written = false;
    std::uint32_t reg_dest = 0;
    std::uint32_t reg_value = 0;
    bool branch_taken = false;
    std::uint32_t next_pc = 0;
    bool hilo_written = false;
    std::uint32_t hi = 0;  // HI after the step, read from the Cpu by the bindings
    std::uint32_t lo = 0;  // LO after the step
    std::string error;
};

// ---------- Multiply / divide hardware, one step at a time ----------
// The 64-bit product / remainder register is split into two 32-bit halves
// (`upper`, `lower`) because JavaScript numbers can't hold 64 bits exactly.

struct MulState {
    std::uint32_t multiplicand = 0;
    std::uint32_t upper = 0;  // product bits 63..32
    std::uint32_t lower = 0;  // product bits 31..0
};

MulState from_mul(const mips::RefinedMulState& s) {
    return {s.multiplicand, static_cast<std::uint32_t>(s.product >> 32), static_cast<std::uint32_t>(s.product)};
}
mips::RefinedMulState to_mul(const MulState& s) {
    return {s.multiplicand, (static_cast<std::uint64_t>(s.upper) << 32) | s.lower};
}

MulState mul_init(std::uint32_t multiplicand, std::uint32_t multiplier, int nbits) {
    return from_mul(mips::refined_mul_init(multiplicand, multiplier, nbits));
}
MulState mul_step(const MulState& s, int nbits) {
    return from_mul(mips::refined_mul_step(to_mul(s), nbits));
}

struct DivState {
    std::uint32_t divisor = 0;
    std::uint32_t upper = 0;  // remainder register bits 63..32
    std::uint32_t lower = 0;  // remainder register bits 31..0
};

DivState from_div(const mips::RefinedDivState& s) {
    return {s.divisor, static_cast<std::uint32_t>(s.remainder >> 32), static_cast<std::uint32_t>(s.remainder)};
}
mips::RefinedDivState to_div(const DivState& s) {
    return {s.divisor, (static_cast<std::uint64_t>(s.upper) << 32) | s.lower};
}

DivState div_init(std::uint32_t dividend, std::uint32_t divisor, int nbits) {
    return from_div(mips::refined_div_init(dividend, divisor, nbits));
}
DivState div_step(const DivState& s, int nbits) {
    return from_div(mips::refined_div_step(to_div(s), nbits));
}

// mult / multu / div / divu as the CPU runs them: HI and LO.
struct HiLo {
    std::uint32_t hi = 0;
    std::uint32_t lo = 0;
};
HiLo run_mult(std::uint32_t a, std::uint32_t b) { const auto r = mips::mult(a, b); return {r.hi, r.lo}; }
HiLo run_multu(std::uint32_t a, std::uint32_t b) { const auto r = mips::multu(a, b); return {r.hi, r.lo}; }
HiLo run_div(std::uint32_t a, std::uint32_t b) { const auto r = mips::div(a, b); return {r.hi, r.lo}; }
HiLo run_divu(std::uint32_t a, std::uint32_t b) { const auto r = mips::divu(a, b); return {r.hi, r.lo}; }

// A whole single-cycle CPU (mips::Cpu) the page can load, poke and step.
class Machine {
public:
    explicit Machine(std::uint32_t mem_bytes) : cpu_(mem_bytes) {}

    std::uint32_t memSize() const { return cpu_.memory().size(); }
    std::uint32_t pc() const { return cpu_.pc(); }
    void setPc(std::uint32_t pc) { cpu_.set_pc(pc); }

    std::uint32_t reg(std::uint32_t r) const {
        return r < mips::RegisterFile::kCount ? cpu_.regs().read(static_cast<std::uint8_t>(r)) : 0;
    }
    void setReg(std::uint32_t r, std::uint32_t v) {
        if (r < mips::RegisterFile::kCount) cpu_.regs().write(static_cast<std::uint8_t>(r), v);
    }

    std::uint32_t hi() const { return cpu_.hi(); }
    std::uint32_t lo() const { return cpu_.lo(); }
    void setHi(std::uint32_t v) { cpu_.set_hi(v); }
    void setLo(std::uint32_t v) { cpu_.set_lo(v); }

    // Out-of-range or unaligned reads give 0 so the page never sees an exception.
    std::uint32_t readWord(std::uint32_t addr) const {
        try {
            return cpu_.memory().read32(addr);
        } catch (const std::exception&) {
            return 0;
        }
    }
    bool writeWord(std::uint32_t addr, std::uint32_t v) {
        try {
            cpu_.memory().write32(addr, v);
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }

    Trace step() {
        Trace out;
        out.pc = cpu_.pc();
        out.fetched = readWord(out.pc);
        try {
            const mips::StepTrace t = cpu_.step();
            out.pc = t.pc;
            out.raw = t.inst.raw;
            out.ctrl = to_control(t.ctrl);
            out.rs_value = t.rs_value;
            out.rt_value = t.rt_value;
            out.alu_a = t.alu_a;
            out.alu_b = t.alu_b;
            out.alu_result = t.alu_result;
            out.alu_zero = t.alu_zero;
            out.mem_read = t.mem_read;
            out.mem_write = t.mem_write;
            out.mem_addr = t.mem_addr;
            out.mem_data = t.mem_data;
            out.reg_written = t.reg_written;
            out.reg_dest = t.reg_dest;
            out.reg_value = t.reg_value;
            out.branch_taken = t.branch_taken;
            out.next_pc = t.next_pc;
            out.hilo_written = t.hilo_written;
        } catch (const std::exception& e) {
            out.error = e.what();
        }
        out.hi = cpu_.hi();
        out.lo = cpu_.lo();
        return out;
    }

private:
    mips::Cpu cpu_;
};

// ---------- Pipelined CPU (mips::PipelineCpu) ----------

// mips::CycleTrace::Slot: which instruction a stage held during one cycle.
struct PipeSlot {
    bool valid = false;  // false: bubble
    std::uint32_t pc = 0;
    std::uint32_t word = 0;
};

// Flat copy of mips::CycleTrace. `error` is set when clock() threw.
struct PipeTrace {
    double cycle = 0;  // uint64 in C++; a JS number holds it exactly far past any real run
    PipeSlot if_stage, id_stage, ex_stage, mem_stage, wb_stage;
    bool stall = false;
    bool flush = false;

    // Values each stage read or produced this cycle, taken from the pipeline registers
    // just before and just after the clock edge (so the figure can label its wires).
    std::uint32_t next_pc = 0;    // PC after the edge
    std::uint32_t id_rs = 0;      // ID read rs (ID/EX after the edge)
    std::uint32_t id_rt = 0;      // ID read rt
    std::uint32_t ex_result = 0;  // EX output (EX/MEM after the edge)
    std::uint32_t mem_addr = 0;   // MEM address (EX/MEM before the edge)
    std::uint32_t mem_wdata = 0;  // sw: the value stored
    std::uint32_t mem_rdata = 0;  // lw: the value loaded (MEM/WB after the edge)
    bool wb_write = false;        // WB wrote a register (MEM/WB before the edge)
    std::uint32_t wb_dest = 0;
    std::uint32_t wb_value = 0;
    std::string error;
};

PipeSlot to_slot(const mips::CycleTrace::Slot& s) { return {s.valid, s.pc, s.word}; }

// A whole pipelined CPU the page can load and clock.
class PipeMachine {
public:
    explicit PipeMachine(std::uint32_t mem_bytes) : cpu_(mem_bytes) {}

    std::uint32_t memSize() const { return cpu_.memory().size(); }
    std::uint32_t pc() const { return cpu_.pc(); }

    std::uint32_t reg(std::uint32_t r) const {
        return r < mips::RegisterFile::kCount ? cpu_.regs().read(static_cast<std::uint8_t>(r)) : 0;
    }
    std::uint32_t hi() const { return cpu_.hi(); }
    std::uint32_t lo() const { return cpu_.lo(); }

    std::uint32_t readWord(std::uint32_t addr) const {
        try {
            return cpu_.memory().read32(addr);
        } catch (const std::exception&) {
            return 0;
        }
    }
    bool writeWord(std::uint32_t addr, std::uint32_t v) {
        try {
            cpu_.memory().write32(addr, v);
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }

    PipeTrace clock() {
        PipeTrace out;
        try {
            const mips::ExMem ex_mem_before = cpu_.ex_mem();
            const mips::MemWb mem_wb_before = cpu_.mem_wb();
            const mips::CycleTrace t = cpu_.clock();
            out.cycle = static_cast<double>(t.cycle);
            out.if_stage = to_slot(t.if_stage);
            out.id_stage = to_slot(t.id_stage);
            out.ex_stage = to_slot(t.ex_stage);
            out.mem_stage = to_slot(t.mem_stage);
            out.wb_stage = to_slot(t.wb_stage);
            out.stall = t.stall;
            out.flush = t.flush;

            out.next_pc = cpu_.pc();
            out.id_rs = cpu_.id_ex().rs_value;
            out.id_rt = cpu_.id_ex().rt_value;
            out.ex_result = cpu_.ex_mem().result.value;
            out.mem_addr = ex_mem_before.result.value;
            out.mem_wdata = ex_mem_before.rt_value;
            out.mem_rdata = cpu_.mem_wb().mem_data;

            const mips::MemWb& wb = mem_wb_before;
            const std::uint32_t dest = wb.ctrl.link ? 31u : (wb.ctrl.reg_dst ? wb.inst.rd : wb.inst.rt);
            out.wb_write = wb.valid && wb.ctrl.reg_write && dest != 0;
            out.wb_dest = dest;
            out.wb_value = wb.ctrl.mem_to_reg ? wb.mem_data : wb.result.value;
        } catch (const std::exception& e) {
            out.error = e.what();
        }
        return out;
    }

private:
    mips::PipelineCpu cpu_;
};

}  // namespace

EMSCRIPTEN_BINDINGS(mipscore) {
    emscripten::value_object<DecodedWord>("DecodedWord")
        .field("raw", &DecodedWord::raw)
        .field("format", &DecodedWord::format)
        .field("op", &DecodedWord::op)
        .field("mnemonic", &DecodedWord::mnemonic)
        .field("opcode", &DecodedWord::opcode)
        .field("rs", &DecodedWord::rs)
        .field("rt", &DecodedWord::rt)
        .field("rd", &DecodedWord::rd)
        .field("shamt", &DecodedWord::shamt)
        .field("funct", &DecodedWord::funct)
        .field("imm_sext", &DecodedWord::imm_sext)
        .field("imm_zext", &DecodedWord::imm_zext)
        .field("target", &DecodedWord::target)
        .field("disassembly", &DecodedWord::disassembly);

    emscripten::function("decode", &decode_word);
    emscripten::function("registerName", &register_name);

    emscripten::value_object<Control>("Control")
        .field("reg_dst", &Control::reg_dst)
        .field("alu_src", &Control::alu_src)
        .field("mem_read", &Control::mem_read)
        .field("mem_write", &Control::mem_write)
        .field("mem_to_reg", &Control::mem_to_reg)
        .field("reg_write", &Control::reg_write)
        .field("branch", &Control::branch)
        .field("jump", &Control::jump)
        .field("jump_reg", &Control::jump_reg)
        .field("link", &Control::link)
        .field("hilo_write", &Control::hilo_write)
        .field("from_hi", &Control::from_hi)
        .field("from_lo", &Control::from_lo)
        .field("alu_op", &Control::alu_op);
    emscripten::function("control", &control_word);

    emscripten::value_object<Trace>("Trace")
        .field("fetched", &Trace::fetched)
        .field("pc", &Trace::pc)
        .field("raw", &Trace::raw)
        .field("ctrl", &Trace::ctrl)
        .field("rs_value", &Trace::rs_value)
        .field("rt_value", &Trace::rt_value)
        .field("alu_a", &Trace::alu_a)
        .field("alu_b", &Trace::alu_b)
        .field("alu_result", &Trace::alu_result)
        .field("alu_zero", &Trace::alu_zero)
        .field("mem_read", &Trace::mem_read)
        .field("mem_write", &Trace::mem_write)
        .field("mem_addr", &Trace::mem_addr)
        .field("mem_data", &Trace::mem_data)
        .field("reg_written", &Trace::reg_written)
        .field("reg_dest", &Trace::reg_dest)
        .field("reg_value", &Trace::reg_value)
        .field("branch_taken", &Trace::branch_taken)
        .field("next_pc", &Trace::next_pc)
        .field("hilo_written", &Trace::hilo_written)
        .field("hi", &Trace::hi)
        .field("lo", &Trace::lo)
        .field("error", &Trace::error);

    emscripten::value_object<MulState>("MulState")
        .field("multiplicand", &MulState::multiplicand)
        .field("upper", &MulState::upper)
        .field("lower", &MulState::lower);
    emscripten::function("mulInit", &mul_init);
    emscripten::function("mulStep", &mul_step);

    emscripten::value_object<DivState>("DivState")
        .field("divisor", &DivState::divisor)
        .field("upper", &DivState::upper)
        .field("lower", &DivState::lower);
    emscripten::function("divInit", &div_init);
    emscripten::function("divStep", &div_step);

    emscripten::value_object<HiLo>("HiLo")
        .field("hi", &HiLo::hi)
        .field("lo", &HiLo::lo);
    emscripten::function("mult", &run_mult);
    emscripten::function("multu", &run_multu);
    emscripten::function("div", &run_div);
    emscripten::function("divu", &run_divu);

    emscripten::class_<Machine>("Machine")
        .constructor<std::uint32_t>()
        .function("memSize", &Machine::memSize)
        .function("pc", &Machine::pc)
        .function("setPc", &Machine::setPc)
        .function("reg", &Machine::reg)
        .function("setReg", &Machine::setReg)
        .function("hi", &Machine::hi)
        .function("lo", &Machine::lo)
        .function("setHi", &Machine::setHi)
        .function("setLo", &Machine::setLo)
        .function("readWord", &Machine::readWord)
        .function("writeWord", &Machine::writeWord)
        .function("step", &Machine::step);

    emscripten::value_object<PipeSlot>("PipeSlot")
        .field("valid", &PipeSlot::valid)
        .field("pc", &PipeSlot::pc)
        .field("word", &PipeSlot::word);
    emscripten::value_object<PipeTrace>("PipeTrace")
        .field("cycle", &PipeTrace::cycle)
        .field("if_stage", &PipeTrace::if_stage)
        .field("id_stage", &PipeTrace::id_stage)
        .field("ex_stage", &PipeTrace::ex_stage)
        .field("mem_stage", &PipeTrace::mem_stage)
        .field("wb_stage", &PipeTrace::wb_stage)
        .field("stall", &PipeTrace::stall)
        .field("flush", &PipeTrace::flush)
        .field("next_pc", &PipeTrace::next_pc)
        .field("id_rs", &PipeTrace::id_rs)
        .field("id_rt", &PipeTrace::id_rt)
        .field("ex_result", &PipeTrace::ex_result)
        .field("mem_addr", &PipeTrace::mem_addr)
        .field("mem_wdata", &PipeTrace::mem_wdata)
        .field("mem_rdata", &PipeTrace::mem_rdata)
        .field("wb_write", &PipeTrace::wb_write)
        .field("wb_dest", &PipeTrace::wb_dest)
        .field("wb_value", &PipeTrace::wb_value)
        .field("error", &PipeTrace::error);
    emscripten::class_<PipeMachine>("PipeMachine")
        .constructor<std::uint32_t>()
        .function("memSize", &PipeMachine::memSize)
        .function("pc", &PipeMachine::pc)
        .function("reg", &PipeMachine::reg)
        .function("hi", &PipeMachine::hi)
        .function("lo", &PipeMachine::lo)
        .function("readWord", &PipeMachine::readWord)
        .function("writeWord", &PipeMachine::writeWord)
        .function("clock", &PipeMachine::clock);
}
