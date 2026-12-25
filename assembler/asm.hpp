#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mips {

std::uint8_t parse_register(const std::string& text);

std::vector<std::string> split_line(const std::string& line);

std::int32_t parse_number(const std::string& text);

std::uint32_t assemble_line(const std::string& line);

std::vector<std::uint32_t> assemble(const std::vector<std::string>& lines);

}  // namespace mips
