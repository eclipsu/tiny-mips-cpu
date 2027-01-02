cmake_minimum_required(VERSION 3.16)
project(mips_pipe_emu LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Core emulator library: pure logic, no I/O, so it can later be compiled to WebAssembly.
add_library(mipscore
    src/memory.cpp
    src/regfile.cpp
    src/alu.cpp
    src/multiplier.cpp
    src/divider.cpp
    src/fpu.cpp
    src/decode.cpp
    src/control.cpp
    src/cpu.cpp
    src/pipeline.cpp
)
target_include_directories(mipscore PUBLIC src)
target_compile_options(mipscore PRIVATE -Wall -Wextra -Wpedantic)

option(MIPS_BUILD_TESTS "Build the unit tests" ON)
if(MIPS_BUILD_TESTS)
    enable_testing()

    # One small test program per unit, linking only the sources that unit needs,
    # so each unit can be tested before the rest of the core exists.
    # No test framework: tests/check.hpp prints PASS/FAIL lines and a summary.
    function(mips_unit_test unit)
        add_executable(test_${unit} EXCLUDE_FROM_ALL tests/test_${unit}.cpp ${ARGN})
        target_include_directories(test_${unit} PRIVATE src tests)
        target_compile_options(test_${unit} PRIVATE -Wall -Wextra -Wpedantic)
        add_test(NAME ${unit} COMMAND test_${unit})
    endfunction()

    mips_unit_test(regfile    src/regfile.cpp)
    mips_unit_test(memory     src/memory.cpp)
    mips_unit_test(alu        src/alu.cpp)
    mips_unit_test(multiplier src/multiplier.cpp)
    mips_unit_test(divider    src/divider.cpp)
    mips_unit_test(fpu        src/fpu.cpp)
    mips_unit_test(decode     src/decode.cpp src/regfile.cpp)   # disassemble() uses RegisterFile::name
    mips_unit_test(control    src/control.cpp)
    mips_unit_test(cpu        src/memory.cpp src/regfile.cpp src/alu.cpp src/multiplier.cpp src/divider.cpp
                              src/decode.cpp src/control.cpp src/cpu.cpp)
    mips_unit_test(pipeline   src/memory.cpp src/regfile.cpp src/alu.cpp src/multiplier.cpp src/divider.cpp
                              src/decode.cpp src/control.cpp src/cpu.cpp src/pipeline.cpp)
    mips_unit_test(asm        assembler/asm.cpp src/regfile.cpp src/decode.cpp)
    target_include_directories(test_asm PRIVATE assembler)

    # Randomized floating-point addition test
    add_executable(fuzz_fpu EXCLUDE_FROM_ALL tests/fuzz_fpu.cpp src/fpu.cpp)
    target_include_directories(fuzz_fpu PRIVATE src)
    target_compile_options(fuzz_fpu PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Debug tool: print every field decode() returns for one word. `make probe WORD=0x...`
add_executable(probe_decode EXCLUDE_FROM_ALL tools/probe_decode.cpp src/decode.cpp src/regfile.cpp)
target_include_directories(probe_decode PRIVATE src)

add_executable(probe_asm EXCLUDE_FROM_ALL tools/probe_asm.cpp assembler/asm.cpp src/decode.cpp src/regfile.cpp)
target_include_directories(probe_asm PRIVATE src assembler)

add_executable(probe_run EXCLUDE_FROM_ALL tools/probe_run.cpp assembler/asm.cpp src/memory.cpp src/regfile.cpp
               src/alu.cpp src/multiplier.cpp src/divider.cpp src/decode.cpp src/control.cpp src/cpu.cpp
               src/pipeline.cpp)
target_include_directories(probe_run PRIVATE src assembler)

add_executable(tmrun EXCLUDE_FROM_ALL runner/tmrun.cpp src/memory.cpp src/regfile.cpp src/alu.cpp
               src/multiplier.cpp src/divider.cpp src/decode.cpp src/control.cpp src/cpu.cpp src/pipeline.cpp)
target_include_directories(tmrun PRIVATE src)

add_executable(tmas EXCLUDE_FROM_ALL assembler/tmas.cpp assembler/asm.cpp src/decode.cpp src/regfile.cpp)
target_include_directories(tmas PRIVATE src assembler)
