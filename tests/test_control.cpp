// Control unit tests: the control signal table for the single-cycle datapath.
// Run with:  make control
//
// Lecture 19, slides 24-25. One section per instruction; each line is one signal.

#include "check.hpp"
#include "control.hpp"
#include "names.hpp"

using namespace t;
using namespace mips;

int main() {
    return run("Control", [] {
        section("1. add (R-type): write rd from the ALU", [] {
            ControlSignals c = control_for(Op::Add);
            check("RegDst = 1 (destination is rd)", c.reg_dst, true);
            check("RegWrite = 1", c.reg_write, true);
            check("ALUSrc = 0 (second operand is rt)", c.alu_src, false);
            check("MemRead = 0", c.mem_read, false);
            check("MemWrite = 0", c.mem_write, false);
            check("MemToReg = 0 (write back the ALU result)", c.mem_to_reg, false);
            check("ALU op is Add", c.alu_op, AluOp::Add);
        });

        section("2. addi: immediate in, write rt", [] {
            ControlSignals c = control_for(Op::Addi);
            check("RegDst = 0 (destination is rt)", c.reg_dst, false);
            check("ALUSrc = 1 (second operand is the immediate)", c.alu_src, true);
            check("RegWrite = 1", c.reg_write, true);
            check("ALU op is Add", c.alu_op, AluOp::Add);
        });

        section("3. lw: read memory into rt", [] {
            ControlSignals c = control_for(Op::Lw);
            check("MemRead = 1", c.mem_read, true);
            check("MemToReg = 1 (write back the loaded word)", c.mem_to_reg, true);
            check("RegWrite = 1", c.reg_write, true);
            check("ALUSrc = 1 (address = rs + offset)", c.alu_src, true);
            check("RegDst = 0 (destination is rt)", c.reg_dst, false);
        });

        section("4. sw: write memory, no register", [] {
            ControlSignals c = control_for(Op::Sw);
            check("MemWrite = 1", c.mem_write, true);
            check("RegWrite = 0", c.reg_write, false);
            check("ALUSrc = 1 (address = rs + offset)", c.alu_src, true);
        });

        section("5. beq: subtract to compare, then branch", [] {
            ControlSignals c = control_for(Op::Beq);
            check("Branch = 1", c.branch, true);
            check("RegWrite = 0", c.reg_write, false);
            check("ALUSrc = 0 (compare rs with rt)", c.alu_src, false);
            check("ALU op is Sub (zero flag means rs == rt)", c.alu_op, AluOp::Sub);
        });

        section("6. j / jal / jr", [] {
            ControlSignals j = control_for(Op::J);
            check("j: Jump = 1", j.jump, true);
            check("j: RegWrite = 0", j.reg_write, false);

            ControlSignals jal = control_for(Op::Jal);
            check("jal: Jump = 1", jal.jump, true);
            check("jal: Link = 1 (save PC + 4)", jal.link, true);
            check("jal: RegWrite = 1 (writes $ra)", jal.reg_write, true);

            ControlSignals jr = control_for(Op::Jr);
            check("jr: Jump = 1", jr.jump, true);
            check("jr: JumpReg = 1 (target comes from rs)", jr.jump_reg, true);
            check("jr: RegWrite = 0", jr.reg_write, false);
        });

        // lui $t0, 0x1234 -> $t0 = 0x12340000.
        // AluOp::Lui computes (b & 0xFFFF) << 16 and ignores a.
        // AluOp::Sll would compute a << b, which for lui is rs (0) shifted: always 0.
        section("7. lui: immediate into the upper half of rt", [] {
            ControlSignals c = control_for(Op::Lui);
            check("ALU op is Lui", c.alu_op, AluOp::Lui, "not Sll: that shifts rs, which is 0");
            check("ALUSrc = 1", c.alu_src, true);
            check("RegWrite = 1", c.reg_write, true);
            check("RegDst = 0 (destination is rt)", c.reg_dst, false);
        });

        // Lecture 14, slide 15: mult has no destination register; the product goes to HI:LO.
        section("7b. mult / multu / div / divu: write HI:LO, not a general register", [] {
            for (Op op : {Op::Mult, Op::Multu, Op::Div, Op::Divu}) {
                ControlSignals c = control_for(op);
                const std::string n = name_of(op) + ": ";
                check(n + "HiLoWrite = 1", c.hilo_write, true);
                check(n + "RegWrite = 0 (no rd)", c.reg_write, false,
                      "mult writes HI and LO only; the register file is untouched");
                check(n + "MemRead = 0", c.mem_read, false);
                check(n + "MemWrite = 0", c.mem_write, false);
                check(n + "Branch = 0", c.branch, false);
                check(n + "Jump = 0", c.jump, false);
                check(n + "FromHi = 0", c.from_hi, false);
                check(n + "FromLo = 0", c.from_lo, false);
            }
        });

        section("7c. mfhi / mflo: copy HI or LO into rd", [] {
            ControlSignals hi = control_for(Op::Mfhi);
            check("mfhi: RegWrite = 1", hi.reg_write, true);
            check("mfhi: RegDst = 1 (destination is rd)", hi.reg_dst, true);
            check("mfhi: FromHi = 1", hi.from_hi, true);
            check("mfhi: FromLo = 0", hi.from_lo, false);
            check("mfhi: HiLoWrite = 0 (reads HI, does not change it)", hi.hilo_write, false);
            check("mfhi: MemToReg = 0", hi.mem_to_reg, false);

            ControlSignals lo = control_for(Op::Mflo);
            check("mflo: RegWrite = 1", lo.reg_write, true);
            check("mflo: RegDst = 1 (destination is rd)", lo.reg_dst, true);
            check("mflo: FromLo = 1", lo.from_lo, true);
            check("mflo: FromHi = 0", lo.from_hi, false);
            check("mflo: HiLoWrite = 0", lo.hilo_write, false);
        });

        // Same signals as sll / srl: only where the amount comes from differs, and that is
        // the datapath's job (the shift-amount mux), not a control signal here.
        section("7d. sllv / srlv: R-type ALU, shifts like sll / srl", [] {
            ControlSignals l = control_for(Op::Sllv);
            check("sllv: RegWrite = 1", l.reg_write, true);
            check("sllv: RegDst = 1 (destination is rd)", l.reg_dst, true);
            check("sllv: ALUSrc = 0", l.alu_src, false);
            check("sllv: ALU op is Sll", l.alu_op, AluOp::Sll);
            check("sllv: MemWrite = 0", l.mem_write, false);

            ControlSignals r = control_for(Op::Srlv);
            check("srlv: RegWrite = 1", r.reg_write, true);
            check("srlv: RegDst = 1", r.reg_dst, true);
            check("srlv: ALU op is Srl", r.alu_op, AluOp::Srl);
        });

        section("8. Unknown instruction: every signal off, nothing changes", [] {
            ControlSignals c = control_for(Op::Unknown);
            check("RegWrite = 0", c.reg_write, false);
            check("MemRead = 0", c.mem_read, false);
            check("MemWrite = 0", c.mem_write, false);
            check("Branch = 0", c.branch, false);
            check("Jump = 0", c.jump, false);
            check("HiLoWrite = 0", c.hilo_write, false);
        });

        // The new signals must stay off for everything that is not mult/multu/mfhi/mflo.
        section("9. Old instructions never touch HI/LO", [] {
            for (Op op : {Op::Add, Op::Sub, Op::Slt, Op::Addi, Op::Lw, Op::Sw, Op::Beq, Op::Jal}) {
                ControlSignals c = control_for(op);
                const std::string n = name_of(op) + ": ";
                check(n + "HiLoWrite = 0", c.hilo_write, false);
                check(n + "FromHi = 0", c.from_hi, false);
                check(n + "FromLo = 0", c.from_lo, false);
            }
        });
    });
}
