#include "decode.hpp"
#include "pipeline.hpp"
#include "regfile.hpp"

#include <cstdint>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr std::uint32_t kMemBytes = 64 * 1024;
constexpr std::uint64_t kDefaultMaxCycles = 1'000'000;

const char* kUsage = "usage: tmrun file.hex [-v] [-m] [--max-cycles N]\n"
                     "  -v              print every cycle\n"
                     "  -m, --mem       print memory (non-zero rows)\n"
                     "  --max-cycles N  stop after N cycles (default 1000000)\n";

bool still_running(const mips::PipelineCpu& cpu, std::uint32_t end) {
    auto inside = [end](bool valid, std::uint32_t pc) { return valid && pc < end; };
    return cpu.pc() < end || inside(cpu.if_id().valid, cpu.if_id().pc) ||
           inside(cpu.id_ex().valid, cpu.id_ex().pc) || inside(cpu.ex_mem().valid, cpu.ex_mem().pc) ||
           inside(cpu.mem_wb().valid, cpu.mem_wb().pc);
}

std::string slot_text(const mips::CycleTrace::Slot& slot) {
    if (!slot.valid) return "-";
    return mips::disassemble(mips::decode(slot.word));
}

void print_cycle(const mips::CycleTrace& t) {
    std::cout << std::setw(5) << t.cycle + 1 << "  " << std::left << "IF " << std::setw(24) << slot_text(t.if_stage)
              << "ID " << std::setw(24) << slot_text(t.id_stage) << "EX " << std::setw(24) << slot_text(t.ex_stage)
              << "MEM " << std::setw(24) << slot_text(t.mem_stage) << "WB " << std::setw(t.stall || t.flush ? 24 : 0)
              << slot_text(t.wb_stage) << std::right;
    if (t.stall) std::cout << "  stall";
    if (t.flush) std::cout << "  flush";
    std::cout << "\n";
}

std::string hex8(std::uint32_t v) {
    std::ostringstream os;
    os << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return os.str();
}

std::string reg_cell(const std::string& name, std::uint32_t v) {
    std::ostringstream os;
    os << std::left << std::setw(6) << name << std::right << hex8(v) << std::setw(12)
       << static_cast<std::int32_t>(v);
    return os.str();
}

void print_registers(const mips::PipelineCpu& cpu) {
    std::cout << "registers\n";
    for (std::uint8_t r = 0; r < 16; ++r) {
        std::cout << "  " << reg_cell(mips::RegisterFile::name(r), cpu.regs().read(r)) << "      "
                  << reg_cell(mips::RegisterFile::name(r + 16), cpu.regs().read(r + 16)) << "\n";
    }
    std::cout << "  " << reg_cell("hi", cpu.hi()) << "      " << reg_cell("lo", cpu.lo()) << "\n";
}

void print_memory(const mips::PipelineCpu& cpu, std::uint32_t program_end) {
    std::cout << "memory (non-zero rows, program ends at " << hex8(program_end) << ")\n";
    const mips::Memory& mem = cpu.memory();
    bool any = false;
    for (std::uint32_t row = 0; row + 16 <= mem.size(); row += 16) {
        std::uint32_t w[4];
        bool zero = true;
        for (int i = 0; i < 4; ++i) {
            w[i] = mem.read32(row + 4 * i);
            zero = zero && w[i] == 0;
        }
        if (zero) continue;
        any = true;
        std::cout << "  " << hex8(row) << "  ";
        for (int i = 0; i < 4; ++i) std::cout << " " << hex8(w[i]);
        std::cout << "\n";
    }
    if (!any) std::cout << "  (all zero)\n";
}

void print_stat(const std::string& label, const std::string& value) {
    std::cout << "  " << std::left << std::setw(10) << label << std::right << value << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string input;
    bool verbose = false;
    bool show_mem = false;
    std::uint64_t max_cycles = kDefaultMaxCycles;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            std::cout << kUsage;
            return 0;
        } else if (arg == "-v") {
            verbose = true;
        } else if (arg == "-m" || arg == "--mem") {
            show_mem = true;
        } else if (arg == "--max-cycles") {
            if (i + 1 >= argc) {
                std::cerr << "tmrun: --max-cycles needs a number\n";
                return 1;
            }
            try {
                max_cycles = std::stoull(argv[++i]);
            } catch (const std::exception&) {
                std::cerr << "tmrun: bad number for --max-cycles: " << argv[i] << "\n";
                return 1;
            }
        } else if (arg[0] == '-') {
            std::cerr << "tmrun: unknown flag " << arg << "\n";
            return 1;
        } else if (input.empty()) {
            input = arg;
        } else {
            std::cerr << "tmrun: only one input file\n";
            return 1;
        }
    }

    if (input.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::ifstream file(input);
    if (!file) {
        std::cerr << "tmrun: can't open " << input << "\n";
        return 1;
    }

    std::vector<std::uint32_t> words;
    std::string line;
    int line_no = 0;
    while (std::getline(file, line)) {
        ++line_no;
        std::istringstream in(line);
        std::string tok;
        if (!(in >> tok)) continue;
        std::size_t used = 0;
        unsigned long value = 0;
        try {
            value = std::stoul(tok, &used, 16);
        } catch (const std::exception&) {
            used = 0;
        }
        if (used != tok.size() || value > 0xFFFFFFFFul) {
            std::cerr << "tmrun: " << input << ":" << line_no << ": not a hex word: " << tok << "\n";
            return 1;
        }
        words.push_back(static_cast<std::uint32_t>(value));
    }

    const std::uint32_t end = static_cast<std::uint32_t>(words.size() * 4);
    if (end > kMemBytes) {
        std::cerr << "tmrun: program is " << end << " bytes, memory is only " << kMemBytes << "\n";
        return 1;
    }

    mips::PipelineCpu cpu(kMemBytes);
    cpu.load_program(0, words);

    std::uint64_t cycles = 0, stalls = 0, flushes = 0, retired = 0;
    while (still_running(cpu, end) && cycles < max_cycles) {
        mips::CycleTrace t = cpu.clock();
        ++cycles;
        stalls += t.stall;
        flushes += t.flush;
        if (t.wb_stage.valid && t.wb_stage.pc < end) ++retired;
        if (verbose) print_cycle(t);
    }

    if (verbose) std::cout << "\n";

    std::ostringstream cpi;
    if (retired > 0) cpi << std::fixed << std::setprecision(2) << double(cycles) / double(retired);
    else cpi << "-";

    std::cout << "run\n";
    print_stat("file", input);
    print_stat("loaded", std::to_string(words.size()) + " words");
    print_stat("executed", std::to_string(retired) + " instructions");
    print_stat("cycles", std::to_string(cycles));
    print_stat("stalls", std::to_string(stalls));
    print_stat("flushes", std::to_string(flushes));
    print_stat("CPI", cpi.str());
    if (cycles >= max_cycles && still_running(cpu, end)) {
        print_stat("stopped", "hit --max-cycles " + std::to_string(max_cycles));
    }
    std::cout << "\n";

    print_registers(cpu);
    if (show_mem) {
        std::cout << "\n";
        print_memory(cpu, end);
    }
    return 0;
}
