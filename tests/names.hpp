#pragma once

// Test-only names for the emulator's enums, so a failure prints "Op::Addi" instead of a number.
// t::show() finds name_of() through the enum's namespace, so these live in namespace mips.
// They are NOT part of the emulator.

#include "alu.hpp"
#include "decode.hpp"

#include <string>

namespace mips {

inline std::string name_of(Format f) {
    switch (f) {
        case Format::R:       return "Format::R";
        case Format::I:       return "Format::I";
        case Format::J:       return "Format::J";
        case Format::Unknown: return "Format::Unknown";
    }
    return "Format(" + std::to_string(static_cast<int>(f)) + ")";
}

inline std::string name_of(Op op) {
    switch (op) {
        case Op::Unknown: return "Op::Unknown";
        case Op::Sll:  return "Op::Sll";
        case Op::Srl:  return "Op::Srl";
        case Op::Sra:  return "Op::Sra";
        case Op::Sllv: return "Op::Sllv";
        case Op::Srlv: return "Op::Srlv";
        case Op::Jr:   return "Op::Jr";
        case Op::Add:  return "Op::Add";
        case Op::Sub:  return "Op::Sub";
        case Op::And:  return "Op::And";
        case Op::Or:   return "Op::Or";
        case Op::Xor:  return "Op::Xor";
        case Op::Nor:  return "Op::Nor";
        case Op::Slt:  return "Op::Slt";
        case Op::Addi: return "Op::Addi";
        case Op::Slti: return "Op::Slti";
        case Op::Andi: return "Op::Andi";
        case Op::Ori:  return "Op::Ori";
        case Op::Lui:  return "Op::Lui";
        case Op::Lw:   return "Op::Lw";
        case Op::Sw:   return "Op::Sw";
        case Op::Beq:  return "Op::Beq";
        case Op::Bne:  return "Op::Bne";
        case Op::J:    return "Op::J";
        case Op::Jal:  return "Op::Jal";
        case Op::Mult:  return "Op::Mult";
        case Op::Multu: return "Op::Multu";
        case Op::Mfhi:  return "Op::Mfhi";
        case Op::Mflo:  return "Op::Mflo";
        case Op::Div:   return "Op::Div";
        case Op::Divu:  return "Op::Divu";
    }
    return "Op(" + std::to_string(static_cast<int>(op)) + ")";
}

inline std::string name_of(AluOp op) {
    switch (op) {
        case AluOp::Add:  return "AluOp::Add";
        case AluOp::Sub:  return "AluOp::Sub";
        case AluOp::And:  return "AluOp::And";
        case AluOp::Or:   return "AluOp::Or";
        case AluOp::Xor:  return "AluOp::Xor";
        case AluOp::Nor:  return "AluOp::Nor";
        case AluOp::Slt:  return "AluOp::Slt";
        case AluOp::Sltu: return "AluOp::Sltu";
        case AluOp::Sll:  return "AluOp::Sll";
        case AluOp::Srl:  return "AluOp::Srl";
        case AluOp::Sra:  return "AluOp::Sra";
        case AluOp::Lui:  return "AluOp::Lui";
    }
    return "AluOp(" + std::to_string(static_cast<int>(op)) + ")";
}

}  // namespace mips
