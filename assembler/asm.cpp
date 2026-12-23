#include "asm.hpp"

#include "encode.hpp"
#include "regfile.hpp"

#include <cctype>
#include <map>
#include <stdexcept>
#include <string>

namespace mips {

namespace {

enum class Shape {
    RdRsRt,     // add  rd, rs, rt        and, or, xor, nor, slt, sub
    RdRtShamt,  // sll  rd, rt, 4         srl, sra
    RdRtRs,     // sllv rd, rt, rs        srlv           (the amount register comes last)
    Rs,         // jr   rs
    RsRt,       // mult rs, rt            multu, div, divu
    Rd,         // mfhi rd                mflo
    RtRsImm,    // addi rt, rs, -6        slti, andi, ori
    RtImm,      // lui  rt, 0x1234
    RtOffRs,    // lw   rt, 4(rs)         sw
    RsRtOff,    // beq  rs, rt, -3        bne            (offset in instructions, from PC + 4)
    Target,     // j    2                 jal            (address / 4)
};

struct InstrInfo {
    Shape shape;
    std::uint8_t opcode;
    std::uint8_t funct;
};

const std::map<std::string, InstrInfo> kInstructions = {
    {"add",   {Shape::RdRsRt,    0x00, 0x20}},
    {"sub",   {Shape::RdRsRt,    0x00, 0x22}},
    {"and",   {Shape::RdRsRt,    0x00, 0x24}},
    {"or",    {Shape::RdRsRt,    0x00, 0x25}},
    {"xor",   {Shape::RdRsRt,    0x00, 0x26}},
    {"nor",   {Shape::RdRsRt,    0x00, 0x27}},
    {"slt",   {Shape::RdRsRt,    0x00, 0x2A}},

    {"sll",   {Shape::RdRtShamt, 0x00, 0x00}},
    {"srl",   {Shape::RdRtShamt, 0x00, 0x02}},
    {"sra",   {Shape::RdRtShamt, 0x00, 0x03}},
    {"sllv",  {Shape::RdRtRs,    0x00, 0x04}},
    {"srlv",  {Shape::RdRtRs,    0x00, 0x06}},

    {"jr",    {Shape::Rs,        0x00, 0x08}},

    {"mfhi",  {Shape::Rd,        0x00, 0x10}},
    {"mflo",  {Shape::Rd,        0x00, 0x12}},
    {"mult",  {Shape::RsRt,      0x00, 0x18}},
    {"multu", {Shape::RsRt,      0x00, 0x19}},
    {"div",   {Shape::RsRt,      0x00, 0x1A}},
    {"divu",  {Shape::RsRt,      0x00, 0x1B}},

    {"addi",  {Shape::RtRsImm,   0x08, 0x00}},
    {"slti",  {Shape::RtRsImm,   0x0A, 0x00}},
    {"andi",  {Shape::RtRsImm,   0x0C, 0x00}},
    {"ori",   {Shape::RtRsImm,   0x0D, 0x00}},
    {"lui",   {Shape::RtImm,     0x0F, 0x00}},

    {"lw",    {Shape::RtOffRs,   0x23, 0x00}},
    {"sw",    {Shape::RtOffRs,   0x2B, 0x00}},

    {"beq",   {Shape::RsRtOff,   0x04, 0x00}},
    {"bne",   {Shape::RsRtOff,   0x05, 0x00}},

    {"j",     {Shape::Target,    0x02, 0x00}},
    {"jal",   {Shape::Target,    0x03, 0x00}},
};

}  // namespace

std::uint8_t parse_register(const std::string& text) {
    if (text.empty() || text[0] != '$') {
        throw std::invalid_argument("bad register: \"" + text + "\" (registers start with $)");
    }

    std::optional<std::uint8_t> reg = RegisterFile::index_of(text);

    if (!reg.has_value()) {
        throw std::invalid_argument("bad register: \"" + text + "\"");
    }

    return reg.value();
}

std::vector<std::string> split_line(const std::string& line) {
    std::vector<std::string> result;
    std::string buffer = "";

    auto flush = [&] {
        if (!buffer.empty()) {
            result.push_back(buffer);
            buffer.clear();
        }
    };

    for (char ch : line) {
        if (ch == '#') {
            break;
        }
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            flush();
            continue;
        }
        buffer += ch;
    }
    flush();
    return result;
}

std::uint32_t assemble_line(const std::string& line) {
    std::vector<std::string> tokens = split_line(line);
    if (tokens.empty()) {
        throw std::invalid_argument("empty line: no instruction");
    }

    static const std::map<std::string, std::uint8_t> kRType = {
        {"add", 0x20}, {"sub", 0x22}, {"and", 0x24}, {"or", 0x25},
        {"xor", 0x26}, {"nor", 0x27}, {"slt", 0x2A},
    };

    const std::string& name = tokens[0];
    auto it = kRType.find(name);
    if (it == kRType.end()) {
        throw std::invalid_argument("unknown instruction \"" + name + "\"");
    }

    if (tokens.size() != 4) {
        throw std::invalid_argument(name + " needs 3 registers: " + name + " rd, rs, rt");
    }

    std::uint8_t rd = parse_register(tokens[1]);
    std::uint8_t rs = parse_register(tokens[2]);
    std::uint8_t rt = parse_register(tokens[3]);

    return enc_r(it->second, rs, rt, rd);
}

}  // namespace mips
