#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "asm.hpp"


bool write_lines(const std::string& output_path, const std::vector<std::uint32_t>& lines) {

    if (output_path.empty()) {
        for (auto w : lines) std::cout << std::hex << std::setw(8) << std::setfill('0') << w << '\n';
        return true;
    }
    
    std::ofstream out(output_path);
    if (!out) {
        std::cerr << "tmas: can't open " << output_path << "\n";
        return false;
    }

    for (const auto& line : lines) {
        out << std::hex << std::setw(8) << std::setfill('0') << line << '\n';
    }

    return true;
}



int main(int argc, char** argv) {
    std::string input;
    std::string output;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            std::cout << "usage: tmas file.s [-o out.hex]\n";
            return 0;
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "tmas: -o needs a file name\n";
                return 1;
            }
            if (!output.empty()) {
                std::cerr << "tmas: -o given twice\n";
                return 1;
            }
            output = argv[++i];
        } else if (arg[0] == '-') {
            std::cerr << "tmas: unknown flag " << arg << "\n";
            return 1;
        } else if (input.empty()) {
            input = arg;
        } else {
            std::cerr << "tmas: only one input file\n";
            return 1;
        }
    }

    if (input.empty()) {
        std::cerr << "usage: tmas file.s [-o out.hex]\n";
        return 1;
    }


    std::ifstream file(input);
    if (!file) { std::cerr << "tmas: can't open " << input << "\n"; return 1; }

    std::vector<std::string> lines;
    std::string line;

    while (std::getline(file, line)) lines.push_back(std::move(line));

    std::vector<std::uint32_t> words;
    try {
        words = mips::assemble(lines);
    } catch (const std::exception& e) {
        std::cerr << "tmas: " << e.what();
        return 1;
    }
    
    return write_lines(output, words) ? 0 : 1;
}