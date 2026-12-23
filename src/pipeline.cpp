#include "pipeline.hpp"
#include "decode.hpp"
#include "multiplier.hpp"
#include "divider.hpp"

#include "alu.hpp"

#include <stdexcept>

namespace mips {

bool is_shift(Op op) {
    return op == Op::Srl || op == Op::Sll || op == Op::Sra; 
}

// sllv / srlv: shift rt by the amount in rs instead of shamt.
bool is_variable_shift(Op op) {
    return op == Op::Sllv || op == Op::Srlv;
}

bool does_zero_extend(Op op) {
    return op == Op::Andi || op == Op::Ori || op == Op::Lui; 
}

std::uint8_t dest_reg(const Instruction& inst, const ControlSignals& ctrl) {
    if (ctrl.link) return 31;
    return static_cast<std::uint8_t>(ctrl.reg_dst ? inst.rd : inst.rt);
}

PipelineCpu::PipelineCpu(std::uint32_t mem_bytes) : mem_(mem_bytes) {}

void PipelineCpu::load_program(std::uint32_t base, const std::vector<std::uint32_t>& words) {
    for (std::size_t i = 0; i < words.size(); ++i) {
        mem_.write32(base + static_cast<std::uint32_t>(4 * i), words[i]);
    }
}

CycleTrace PipelineCpu::clock() {
    CycleTrace trace;
    trace.cycle = cycle_;

    trace.if_stage = {true, pc_, mem_.read32(pc_)};
    trace.id_stage = {if_id_.valid, if_id_.pc, if_id_.word};
    trace.ex_stage = {id_ex_.valid, id_ex_.pc, id_ex_.inst.raw};
    trace.mem_stage = {ex_mem_.valid, ex_mem_.pc, ex_mem_.inst.raw};
    trace.wb_stage = {mem_wb_.valid, mem_wb_.pc, mem_wb_.inst.raw};

    bool stall = false;
    if (id_ex_.valid && id_ex_.ctrl.mem_read && if_id_.valid) {
        Instruction next = decode(if_id_.word);
        std::uint8_t lw_dest = id_ex_.inst.rt;
        if (lw_dest != 0 && (next.rs == lw_dest || next.rt == lw_dest)) {
            stall = true;
        }
    }

    write_back(mem_wb_);
    MemWb next_mem_wb = memory_stage(ex_mem_);
    ExMem next_ex_mem = execute(id_ex_);
    IdEx next_id_ex;
    IfId next_if_id;

     if (redirect_) {
        pc_ = redirect_pc_;
    } else if (stall) {
        next_if_id = if_id_;
    } else {
        next_id_ex = decode_stage(if_id_);
        next_if_id = fetch();
    }

    // Report what the hazard hardware did (for the UI). A flush wins over a stall,
    // same as the if/else above.
    trace.flush = redirect_;
    trace.stall = stall && !redirect_;

    // Clock edge.
    if_id_ = next_if_id;
    id_ex_ = next_id_ex;
    ex_mem_ = next_ex_mem;
    mem_wb_ = next_mem_wb;
    ++cycle_;

    return trace;
}

// IF: worked example.
IfId PipelineCpu::fetch() {
    IfId out;
    out.valid = true;
    out.pc = pc_;
    out.word = mem_.read32(pc_);
    out.pc_plus4 = pc_ + 4;
    pc_ = out.pc_plus4;
    return out;
}

// ID: decode, generate control, read the register file.˚
IdEx PipelineCpu::decode_stage(const IfId& in) {
    IdEx out;
    if (!in.valid) return out;
    
    out.inst = decode(in.word);
    if(out.inst.op == Op::Unknown) {
        throw std::runtime_error("Unknown Opcode");
    }
    out.ctrl = control_for(out.inst.op);
    out.rs_value = regs_.read(out.inst.rs);
    out.rt_value = regs_.read(out.inst.rt);

    out.valid = true;
    out.pc = in.pc;
    return out;
}

// EX: pick the ALU operands, run the ALU (and the mult/div unit).
ExMem PipelineCpu::execute(const IdEx& in) {
    ExMem out;
    redirect_ = false;
    if (!in.valid) return out;


    auto forward = [&](std::uint8_t reg, std::uint32_t value) {
        if (reg == 0) return value;
        if (ex_mem_.valid && ex_mem_.ctrl.reg_write &&
            dest_reg(ex_mem_.inst, ex_mem_.ctrl) == reg) {
            return ex_mem_.result.value;
        }
        if (mem_wb_.valid && mem_wb_.ctrl.reg_write &&
            dest_reg(mem_wb_.inst, mem_wb_.ctrl) == reg) {
            return mem_wb_.ctrl.mem_to_reg ? mem_wb_.mem_data : mem_wb_.result.value;
        }
        return value;
    };

    std::uint32_t rs_value = forward(in.inst.rs, in.rs_value);
    std::uint32_t rt_value = forward(in.inst.rt, in.rt_value);

    std::uint32_t a = rs_value;
    std::uint32_t b = rt_value;

    if (in.ctrl.alu_src) {
        b = does_zero_extend(in.inst.op) ? in.inst.imm_zext : in.inst.imm_sext;
    }

    if (is_shift(in.inst.op)) {
        a = rt_value;
        b = in.inst.shamt;
    }

    if (is_variable_shift(in.inst.op)) {
        a = rt_value;  // both forwarded, so a value computed just before is used
        b = rs_value;  // the ALU keeps only the low 5 bits
    }

    if (in.inst.op == Op::Lui) {
        b = in.inst.imm_sext;
    }

    AluResult result = alu(in.ctrl.alu_op, a, b);
    out.result = {result.value, result.zero};
    if (in.ctrl.from_hi) out.result.value = hi_;
    if (in.ctrl.from_lo) out.result.value = lo_;
    if (in.ctrl.link)    out.result.value = in.pc + 4;

    if(in.ctrl.hilo_write) {
        switch(in.inst.op) {
            case (Op::Mult): {
                auto r = mult(rs_value, rt_value);
                hi_ = r.hi;
                lo_ = r.lo;
                break;
            }
            case Op::Multu: {
                auto r = multu(rs_value, rt_value);
                hi_ = r.hi;
                lo_ = r.lo;
                break;
            }
            case Op::Div: {
                auto r = div(rs_value, rt_value);
                hi_ = r.hi;
                lo_ = r.lo;
                break;
            }
            case Op::Divu: {
                auto r = divu(rs_value, rt_value);
                hi_ = r.hi;
                lo_ = r.lo;
                break;
            }
            default:
                break;
        }
        
    }

    out.valid = true;

    if (in.ctrl.branch) {
        bool taken = (in.inst.op == Op::Beq) ? out.result.zero : !out.result.zero;
        if (taken) {
            redirect_ = true;
            redirect_pc_ = in.pc + 4 + (static_cast<std::uint32_t>(in.inst.imm_sext) << 2);
        }
    }

    if (in.ctrl.jump) {
        redirect_ = true;
        redirect_pc_ = in.ctrl.jump_reg
            ? rs_value
            : ((in.pc + 4) & 0xF0000000u) | (in.inst.target << 2);
    }

    out.pc = in.pc;
    out.rt_value = rt_value;
    out.ctrl = in.ctrl;
    out.inst = in.inst;

    return out;
}

// MEM: lw / sw.
MemWb PipelineCpu::memory_stage(const ExMem& in) {
    MemWb out;
    if (!in.valid) return out;
    
    // lw
    // rt = addr + imm
    std::uint32_t mem_value = 0;
    if(in.ctrl.mem_read) {
        mem_value = mem_.read32(in.result.value);
        out.mem_data = mem_value;
    }

    // sw
    // addr + imm = rt
    if(in.ctrl.mem_write) {
        mem_.write32(in.result.value, in.rt_value);
        out.mem_data = in.rt_value;
    }

    out.valid = true;
    out.pc = in.pc;
    out.inst = in.inst;
    out.ctrl = in.ctrl;
    out.result = in.result;

    return out;
}

// WB: write the result to the register file.
void PipelineCpu::write_back(const MemWb& in) {
    if (!in.valid) return;

    std::uint32_t w = in.ctrl.reg_dst ? in.inst.rd : in.inst.rt;

    if (in.ctrl.reg_write) {
        std::uint8_t dest;
        std::uint32_t value;
        if (in.inst.op == Op::Jal) {
            dest = 31;
            value = in.pc + 4;
        }
        else if (in.ctrl.mem_to_reg) {
            dest = static_cast<std::uint8_t>(w);
            value = in.mem_data;
        } else {
            dest = static_cast<std::uint8_t>(w);
            value = in.result.value;
        }

        if (in.inst.op == Op::Mfhi) {
            dest = static_cast<std::uint8_t>(in.inst.rd);
            value = hi_;
        }
        else if (in.inst.op == Op::Mflo) {
            dest = static_cast<std::uint8_t>(in.inst.rd);
            value = lo_;
        }
        regs_.write(dest, value);
    }
}

}  // namespace mips
