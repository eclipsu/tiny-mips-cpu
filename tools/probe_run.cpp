// Usage: make probe-run FILE=prog.s
// Assembles a .s file, runs it on both CPUs, and prints the registers they end with.

#include "asm.hpp"
#include "cpu.hpp"
#include "pipeline.hpp"
#include "regfile.hpp"

#include <cstdint>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

constexpr std::uint64_t kMaxCycles = 1'000'000;

std::string hex8(std::uint32_t v) {
    std::ostringstream os;
    os << "0x" << std::hex << std::setw(8) << std::setfill('0') << v;
    return os.str();
}

bool still_running(const mips::PipelineCpu& cpu, std::uint32_t end) {
    auto inside = [end](bool valid, std::uint32_t pc) { return valid && pc < end; };
    return cpu.pc() < end || inside(cpu.if_id().valid, cpu.if_id().pc) ||
           inside(cpu.id_ex().valid, cpu.id_ex().pc) || inside(cpu.ex_mem().valid, cpu.ex_mem().pc) ||
           inside(cpu.mem_wb().valid, cpu.mem_wb().pc);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: " << argv[0] << " file.s\n";
        return 1;
    }

    std::ifstream file(argv[1]);
    if (!file) {
        std::cerr << "can't open " << argv[1] << "\n";
        return 1;
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) lines.push_back(line);

    std::vector<std::uint32_t> words;
    try {
        words = mips::assemble(lines);
    } catch (const std::exception& e) {
        std::cerr << "assemble failed: " << e.what() << "\n";
        return 1;
    }
    const std::uint32_t end = static_cast<std::uint32_t>(words.size() * 4);
    std::cout << words.size() << " instructions, " << end << " bytes\n";

    const std::uint32_t mem_bytes = 64 * 1024;
    mips::Cpu single(mem_bytes);
    mips::PipelineCpu pipe(mem_bytes);
    single.load_program(0, words);
    pipe.load_program(0, words);

    std::uint64_t steps = 0;
    while (single.pc() < end && steps < kMaxCycles) {
        single.step();
        ++steps;
    }

    std::uint64_t cycles = 0, stalls = 0, flushes = 0;
    while (still_running(pipe, end) && cycles < kMaxCycles) {
        mips::CycleTrace t = pipe.clock();
        ++cycles;
        stalls += t.stall;
        flushes += t.flush;
    }

    if (steps >= kMaxCycles || cycles >= kMaxCycles) {
        std::cout << "stopped after " << kMaxCycles << " cycles\n";
    }

    std::cout << "single-cycle: " << steps << " instructions\n";
    std::cout << "pipeline:     " << cycles << " cycles, " << stalls << " stalls, " << flushes << " flushes";
    if (steps > 0) {
        std::cout << ", CPI " << std::fixed << std::setprecision(2) << double(cycles) / double(steps);
    }
    std::cout << "\n\n";

    bool all_match = true;
    std::cout << "reg      pipeline     single-cycle\n";
    for (std::uint8_t r = 1; r < 32; ++r) {
        std::uint32_t p = pipe.regs().read(r);
        std::uint32_t s = single.regs().read(r);
        if (p == 0 && s == 0) continue;
        bool same = p == s;
        all_match = all_match && same;
        std::cout << std::left << std::setw(6) << mips::RegisterFile::name(r) << std::right << "  " << hex8(p)
                  << "  " << hex8(s) << "   " << static_cast<std::int32_t>(p) << (same ? "" : "   differs")
                  << "\n";
    }
    for (auto [label, p, s] : {std::tuple{"HI", pipe.hi(), single.hi()}, std::tuple{"LO", pipe.lo(), single.lo()}}) {
        if (p == 0 && s == 0) continue;
        bool same = p == s;
        all_match = all_match && same;
        std::cout << std::left << std::setw(6) << label << std::right << "  " << hex8(p) << "  " << hex8(s)
                  << "   " << static_cast<std::int32_t>(p) << (same ? "" : "   differs") << "\n";
    }

    return all_match ? 0 : 1;
}
