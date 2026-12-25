#include "asm.hpp"

#include "encode.hpp"
#include "regfile.hpp"

#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <stack>


namespace mips {

namespace {

enum class Shape {
    RdRsRt,     // add  rd, rs, rt        and, or, xor, nor, slt, sub
    RdRtShamt,  // sll  rd, rt, 4         srl, sra
    RdRtRs,     // sllv rd, rt, rs        srlv
    Rs,         // jr   rs
    RsRt,       // mult rs, rt            multu, div, divu
    Rd,         // mfhi rd                mflo
    RtRsImm,    // addi rt, rs, -6        slti, andi, ori
    RtImm,      // lui  rt, 0x1234
    RtOffRs,    // lw   rt, 4(rs)         sw
    RsRtOff,    // beq  rs, rt, -3        bne
    Target,     // j    2                 jal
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

    std::stack<char> stk;
    std::unordered_map<char, char> closeToOpen = {
        {')', '('},
    };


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
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == '(' || ch == ')') {

            if (ch == '(') {
                stk.push(ch);
            } else if (ch == ')') {
                if (stk.empty()) {
                    throw std::invalid_argument("Unmatched closing parenthesis");
                }
                stk.pop();
            }

            flush();
            continue;
        }
        buffer += ch;
    }

    if (!stk.empty()) {
        throw std::invalid_argument("Unclosed opening parenthesis");
    }

    flush();
    return result;
}

std::int32_t parse_number(const std::string& text) {

    if (text.empty()) {
        throw std::invalid_argument("Empty string is not a number");
    }
    
    std::size_t i = 0; // bit read
    std::uint8_t base = 10;
    bool negative = false;

    if (text[0] == '-') {
        negative = true;
        i = 1;
    } else if (text[0] == '+') {
        i = 1;
    }

    if (i == text.size()) {
        throw std::invalid_argument("Sign without digits");
    }

    std::int32_t result = 0;
    

    if (i + 1 < text.size() && text[i] == '0') {
        if (text[i + 1] == 'x' || text[i + 1] == 'X') {
            base = 16;
            i += 2;
        } else if (text[i + 1] == 'b' || text[i + 1] == 'B') {
            base = 2;
            i += 2;
        }
    }

    if (i == text.size()) {
        throw std::invalid_argument("Prefix without digits");
    }

    for(; i < text.size(); ++i) {
        char c = text[i];
        std::int8_t digit = -1;
        
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        }

        if (digit < 0 || digit >= base) {
            throw std::invalid_argument("Invalid character in number");
        }


        if (negative) {
            if (result < (std::numeric_limits<int32_t>::min() + digit) / base)
                throw std::invalid_argument("Input too small");
            result = result * base - digit;
        } else {
            if (result > (std::numeric_limits<int32_t>::max() - digit) / base)
                throw std::invalid_argument("Input too large");
            result = result * base + digit;
        }
    }

    return result;
}



std::uint32_t assemble_line(const std::string& line) {
    std::vector<std::string> tokens = split_line(line);
    if (tokens.empty()) {
        throw std::invalid_argument("empty line: no instruction");
    }

    const std::string& name = tokens[0];
    auto it = kInstructions.find(name);
    if (it == kInstructions.end()) {
        throw std::invalid_argument("unknown instruction \"" + name + "\"");
    }

    if (tokens.size() != 4 && it->second.shape != Shape::Rs && it->second.shape != Shape::Rd && it->second.shape != Shape::RsRt && it->second.shape != Shape::RtImm && it->second.shape != Shape::Target) {
        throw std::invalid_argument(name + " needs 3 registers: " + name + " rd, rs, rt");
    }

    switch (it->second.shape)
    {
    case Shape::RdRsRt: {
        std::uint8_t rd = parse_register(tokens[1]);
        std::uint8_t rs = parse_register(tokens[2]);
        std::uint8_t rt = parse_register(tokens[3]);
        return enc_r(it->second.funct, rs, rt, rd);
    }

    case Shape::RtRsImm : {
        std::uint8_t rt = parse_register(tokens[1]);
        std::uint8_t rs = parse_register(tokens[2]);
        std::int32_t imm = parse_number(tokens[3]);

        bool is_unsigned = (name == "andi" || name == "ori");
        if (is_unsigned) {
            if (imm < 0 || imm > 65535) {
                throw std::invalid_argument(name + " immediate must be 0 to 65535, got " + tokens[3]);
            }
        } else {
            if (imm < -32768 || imm > 32767) {
                throw std::invalid_argument(name + " immediate must be -32768 to 32767, got " + tokens[3]);
            }
        }

        return enc_i(it->second.opcode, rs, rt, imm);
    }

    case Shape::RdRtShamt : {
        std::uint8_t rd = parse_register(tokens[1]);
        std::uint8_t rt = parse_register(tokens[2]);
        std::uint8_t shamt = parse_number(tokens[3]);

        if (shamt & ~31) {
            throw std::invalid_argument(shamt + " shamt amount be 0 to 31, got " + shamt);
        }
        

        return enc_r(it->second.funct, 0, rt, rd, shamt);
    }

    case Shape::RdRtRs : {
        std::uint8_t rd = parse_register(tokens[1]);
        std::uint8_t rt = parse_register(tokens[2]);
        std::uint8_t rs = parse_register(tokens[3]);
        

        return enc_r(it->second.funct, rs, rt, rd);
    }

    case Shape::Rs : {
        if(tokens.size() != 2)
            throw std::invalid_argument("too less or too many arguments");
        std::uint8_t rs = parse_register(tokens[1]);
        return enc_r(it->second.funct, rs, 0, 0);
    }

    case Shape::Rd : {
        if(tokens.size() != 2)
            throw std::invalid_argument("too less or too many arguments");
        std::uint8_t rd = parse_register(tokens[1]);
        return enc_r(it->second.funct, 0, 0, rd);

    }

    case Shape::RsRt : {
        if(tokens.size() != 3)
            throw std::invalid_argument("too less or too many arguments");

        std::uint8_t rs = parse_register(tokens[1]);
        std::uint8_t rt = parse_register(tokens[2]);
        return enc_r(it->second.funct, rs, rt, 0);

    }

    case Shape::RtImm : {
        if(tokens.size() != 3)
            throw std::invalid_argument("too less or too many arguments");

        std::uint8_t rt = parse_register(tokens[1]);
        std::uint32_t imm = parse_number(tokens[2]);

        if (imm < 0 || imm > 65535) {
            throw std::invalid_argument(name + " immediate must be 0 to 65535, got " + tokens[2]);
        }

        return enc_i(it->second.opcode, 0, rt, imm);
        
    }

    case Shape::RtOffRs : {
        if(tokens.size() != 4)
            throw std::invalid_argument("too less or too many arguments");

        std::uint8_t rt = parse_register(tokens[1]);
        std::int32_t offset = parse_number(tokens[2]);
        std::uint8_t rs = parse_register(tokens[3]);

        if (offset < -32768 || offset > 32767) {
            throw std::invalid_argument(name + " offset must be -32768 to 32767, got " + tokens[2]);
        }

        return enc_i(it->second.opcode, rs, rt, offset);

    }

    case Shape::RsRtOff : {
        if(tokens.size() != 4)
            throw std::invalid_argument("too less or too many arguments");

        std::uint8_t rs = parse_register(tokens[1]);
        std::uint8_t rt = parse_register(tokens[2]);
        std::int32_t offset = parse_number(tokens[3]);

        if (offset < -32768 || offset > 32767) {
            throw std::invalid_argument(name + " offset must be -32768 to 32767, got " + tokens[2]);
        }

        return enc_i(it->second.opcode, rs, rt, offset);

    }

    case Shape::Target : {
        if(tokens.size() != 2)
            throw std::invalid_argument("too less or too many arguments");

        std::uint32_t target = parse_number(tokens[1]);

        if (target < 0 || target > 0x0FFFFFFC) {
            throw std::invalid_argument(name + " offset must be 0 to 67108863, got " + tokens[1]);
        }

        if (target & 3) {
            throw std::invalid_argument("bad target address");
        }

        return enc_j(it->second.opcode, target / 4);
    }
    

    default:
        throw std::invalid_argument("unknown instruction\"" + name + "\"");
    }

}

std::vector<std::uint32_t> assemble(const std::vector<std::string>& lines) {
    std::map<std::string, std::uint32_t> labels;
    std::uint32_t addr = 0;
    std::uint32_t PC = 0;
    std::vector<std::uint32_t> words;

    // scan 1
    for (const std::string& line : lines) {
        std::vector<std::string> tokens = split_line(line);

        if (tokens.empty()) {
            continue;
        }

        if (tokens[0].back() == ':') {
            std::string name = tokens[0].substr(0, tokens[0].size() - 1);
            if (labels.count(name)) {
                throw std::invalid_argument("duplicate label: \"" + name + "\" defined twice");
            }
            labels[name] = addr;
            tokens.erase(tokens.begin());
        }

        

        if (!tokens.empty()) {
            addr += 4;
        }
    }

    // scan 2, resolve
    for (const std::string& line : lines) {
        std::vector<std::string> tokens = split_line(line);
        std::string word;

        if (tokens.empty()) {
            continue;
        }

        if (tokens[0].back() == ':') {
            tokens.erase(tokens.begin());
        }

        if (tokens.empty()) {
            continue;
        }

        auto it = labels.find(tokens.back());

        if (it != labels.end()) {
            std::uint32_t target = it->second;

            if (tokens[0] == "beq" || tokens[0] == "bne") {
                std::int32_t offset = (static_cast<std::int32_t>(target) - static_cast<std::int32_t>(PC + 4)) / 4;
                tokens.back() = std::to_string(offset);
            } 
            else if (tokens[0] == "j" || tokens[0] == "jal") {
                tokens.back() = std::to_string(target);
            }
        }

        for (const std::string& tok : tokens) {
            if (!word.empty()) word += " ";
            word += tok;
        }
        
        words.push_back(assemble_line(word));
        PC += 4;
        
    }



    return words;

}

}  // namespace mips
