# tiny-mips-cpu

a 32-bit MIPS cpu written in C++. there are two of them in here: a single-cycle one that runs one
instruction start to finish before touching the next, and a 5-stage pipeline (IF, ID, EX, MEM, WB)
that works on five instructions at once.

it's a subset of MIPS I, built off USM's CE 230 (Computer Systems) lectures (14, 18, 19, 21 and 22)
and Patterson & Hennessy. no `-`, `<`, `*` or `/` in the hardware parts, everything is done on the
bits the way a real cpu would.

if you'd rather see it than read it, here's the visualizer:
[mips.shrestharajeev.com.np](https://mips.shrestharajeev.com.np/)

## the pipeline

`PipelineCpu::clock()` moves all five stages forward one cycle. since up to five instructions are
in flight, everything a later stage needs (control signals, register values, the ALU result) rides
along with the instruction in the pipeline registers `IF/ID`, `ID/EX`, `EX/MEM` and `MEM/WB`. a
`valid` bit marks bubbles.

this part was hard. three things can go wrong when instructions overlap.

an instruction can need a register that an older one hasn't written back yet. instead of waiting,
the value gets forwarded straight from `EX/MEM` or `MEM/WB` (newest first). that covers the ALU
operands, the shift amount, `sw`'s store data, and `mult`/`div`. `mfhi`, `mflo` and `jal`'s
return address are picked in EX too, so they forward like anything else.

a `lw` doesn't have its value until MEM, which is too late for the very next instruction. so the
hazard unit freezes the PC and `IF/ID` for one cycle and slips a bubble into `ID/EX`.

branches and jumps are decided in EX and the cpu guesses "not taken". if it guessed wrong, the two
instructions it fetched behind the branch get flushed. no delay slots.

one smaller detail: write-back runs before decode inside a cycle, which is the "write in the first
half, read in the second half" trick from lecture. so two `nop`s between dependent instructions
are enough even with forwarding turned off.

here's a load-use stall cycle by cycle (6 instructions, 11 cycles, CPI 1.83):

```
cycle                  0   1   2   3   4   5   6   7   8   9   10
addi $t0, $zero, 5     IF  ID  EX  MEM WB
addi $t1, $zero, 7         IF  ID  EX  MEM WB
add  $t2, $t0, $t1             IF  ID  EX  MEM WB              <- $t0, $t1 forwarded
sw   $t2, 256($zero)               IF  ID  EX  MEM WB          <- $t2 forwarded
lw   $t3, 256($zero)                   IF  ID  EX  MEM WB
add  $t4, $t3, $t3                         IF  ID  ID  EX  MEM WB   <- waits 1 cycle for $t3
```

## how i know the pipeline is right

the single-cycle cpu is the answer key. every pipeline test runs the same program on both cpus and
checks that all the registers, HI, LO and every memory word it touched come out identical. the
tests go after the annoying cases on purpose: back-to-back dependent instructions with no `nop`s,
load-use stalls, branches right after branches, loops, `jal`/`jr`, and reading `mfhi`/`mflo` the
cycle after a multiply or divide.

## instructions

| Format    | Instructions                                                                  |
| --------- | ----------------------------------------------------------------------------- |
| R         | `add` `sub` `and` `or` `xor` `nor` `slt` `sll` `srl` `sra` `sllv` `srlv` `jr` |
| R (HI/LO) | `mult` `multu` `div` `divu` `mfhi` `mflo`                                     |
| I         | `addi` `slti` `andi` `ori` `lui` `lw` `sw` `beq` `bne`                        |
| J         | `j` `jal`                                                                     |

## doing it on the bits

subtraction is just adding the two's complement (flip the bits, add one):

```cpp
case AluOp::Sub:
    value = a + (~b + 1);
    break;
```

signed less-than looks at the sign bit of `a - b`, but that's wrong when the subtraction overflows,
so it gets corrected. overflow happens when `a` and `b` have different signs and the result's sign
doesn't match `a`:

```cpp
case AluOp::Slt: {
    std::int32_t difference = a + (~b + 1);
    std::int32_t v = ((a ^ b) & (a ^ difference)) >> 31;
    value = ((difference >> 31) ^ v) & 1;
    break;
}
```

unsigned less-than is the borrow out of bit 31:

```cpp
case AluOp::Sltu: {
    std::uint32_t difference = a + (~b + 1);
    value = ((~a & b) | (~(a ^ b) & difference)) >> 31;
    break;
}
```

arithmetic shift right does a normal shift, then fills the empty top bits with copies of the sign
bit:

```cpp
case AluOp::Sra: {
    std::uint32_t is_negative = (a >> 31) & 1;
    std::uint32_t shamt = b & 31;
    std::uint32_t fill = is_negative ? ~(0xFFFFFFFFu >> shamt) : 0u;
    value = (a >> shamt) | fill;
    break;
}
```

decoding is a shift and a mask per field:

```cpp
std::uint8_t opcode = (word >> 26) & 0x3F;   // bits 31-26
std::uint8_t rs     = (word >> 21) & 0x1F;   // bits 25-21
std::uint8_t rt     = (word >> 16) & 0x1F;   // bits 20-16
std::uint8_t rd     = (word >> 11) & 0x1F;   // bits 15-11
std::uint8_t shamt  = (word >> 6) & 0x1F;    // bits 10-6
std::uint8_t funct  = word & 0x3F;           // bits 5-0

std::uint32_t imm_zext = word & 0xFFFF;
std::int32_t  imm_sext = static_cast<std::int16_t>(imm_zext);
std::uint32_t target   = word & 0x03FFFFFF;
```

multiply and divide don't use `*` or `/` either. `mult`/`multu` run the shift-and-add multiplier
and `div`/`divu` run the restoring divider from lecture 14, 32 rounds each, into HI and LO. you can
step through them one round at a time with `refined_mul_step` and `refined_div_step`.

the full thing is in [`src/alu.cpp`](src/alu.cpp), [`src/decode.cpp`](src/decode.cpp),
[`src/pipeline.cpp`](src/pipeline.cpp), [`src/multiplier.cpp`](src/multiplier.cpp) and
[`src/divider.cpp`](src/divider.cpp).

## build and test

you need a C++17 compiler and CMake 3.16+. there's no test framework, just a tiny harness in
`tests/check.hpp` that prints a line per check.

```bash
make test                    # run every unit, then list the ones that failed
make pipeline                # run one unit (also: regfile, memory, alu, multiplier, divider, decode, control, cpu, asm)
make probe WORD=0x8E080004   # print every field decode() returns
make probe-asm LINE='lw $t0, 4($s0)'   # show what the assembler does with one line
make probe-run FILE=examples/sum.s     # run a .s file on both cpus and compare the registers
```

when something fails it tells you what it expected and what it got:

```
-- 2. I-type: bne $t1, $zero, -6 = 0x1520FFFA (Lecture 19, Q6) --
  PASS  op is bne
  PASS  rs is 9 ($t1)
  FAIL  imm 0xFFFA sign-extends to -6
        expected: -6
        actual:   65530

Decode: 30 passed, 1 failed
```

GitHub Actions runs each unit as its own job (`.github/workflows/tests.yml`).

## the assembler

`tmas` takes a `.s` file and spits out one hex word per line. build it (and `tmrun`) with
`make tmas tmrun`.

![tmas assembling factorial.s](docs/screenshots/tmas.png)

```
                                     address   word
        addi  $a0, $zero, 12         0x00      2004000c
        addi  $v0, $zero, 1          0x04      20020001
        addi  $t0, $zero, 2          0x08      20080002
loop:
        slt   $t1, $a0, $t0          0x0c      0088482a
        bne   $t1, $zero, done       0x10      15200004
        mult  $v0, $a0               0x14      00440018
        mflo  $v0                    0x18      00001012
        addi  $a0, $a0, -1           0x1c      2084ffff
        j     loop                   0x20      08000003
done:                                0x24
```

it does two passes because of labels. `bne` up there jumps to `done`, which is further down, so it
can't be encoded until the assembler has seen the whole file. pass one just counts addresses and
saves where each label is. pass two swaps the label for a number and encodes the line. for `bne`
that's `(0x24 - (0x10 + 4)) / 4 = 4`, the `0004` at the end of `15200004`. `j loop` is just
`0x0c / 4 = 3`.

it also yells at you for stuff like `$t99`, `addi` with a number that doesn't fit in 16 bits, or
`j` to an address that isn't a multiple of 4.

## running programs

`tmrun` loads the hex into the pipelined cpu at address 0 and runs it. 12! = 479001600 ends up in
`$v0` (and `lo`, since that's where `mult` put it). i put 12 there bc 13! overflows in 32 bit.

![tmrun running fact.hex](docs/screenshots/tmrun.png)

`-v` prints every cycle. you can watch `j loop` hit EX at cycle 11, flush the two instructions
fetched behind it, and start the loop again. `-m` dumps memory.

![tmrun -v trace](docs/screenshots/tmrun-trace.png)

`--max-cycles` is for when you wrote an infinite loop. there's no halt instruction yet so it just
stops when the pc runs off the end.

## what's where

```
src/
  memory.*      byte-addressable, big-endian memory
  regfile.*     32 registers, $zero hardwired to 0
  alu.*         ALU operations and the zero flag
  decode.*      instruction fields, opcodes, disassembly
  control.*     control-signal table (Lecture 19, slides 24-25)
  multiplier.*  shift-and-add multiplier (Lecture 14)
  divider.*     restoring divider (Lecture 14)
  cpu.*         single-cycle CPU; step() returns a StepTrace
  pipeline.*    5-stage pipelined CPU; clock() returns a CycleTrace
  encode.hpp    helpers for hand-assembling test programs
assembler/      tmas, the assembler (asm.cpp does the work, tmas.cpp is the command)
runner/         tmrun, loads a hex file into the pipeline and runs it
examples/       .s programs to try
tests/          unit tests, one program per unit (check.hpp is the harness)
tools/          probes for debugging: decode a word, assemble a line, run a .s on both cpus
docs/           screenshots
```

## where it's different from real MIPS

real MIPS I has branch and load delay slots. this doesn't. taken branches flush and load-use
hazards stall, same as Patterson & Hennessy.

addresses are byte addresses, word accesses have to be 4-byte aligned, and memory is big-endian.
`add`, `addi` and `sub` wrap on overflow instead of trapping. dividing by zero doesn't crash, it
just gives you garbage, which is also what real MIPS does.

no floating point yet. if you want to help with that, see
[#6](https://github.com/eclipsu/tiny-mips-cpu/issues/6).

## the visualizer

the visualizer is its own project. it takes this exact C++, compiles it to WebAssembly and runs it
in your browser. it doesn't fake anything, it only draws what the cpu reports each cycle: both
datapaths, a pipeline chart, the multiplier and divider step by step, and an instruction decoder.

try it at [mips.shrestharajeev.com.np](https://mips.shrestharajeev.com.np/).

![Datapath running add](docs/screenshots/datapath-add.png)

![I-type load word in the decoder](docs/screenshots/i-type-lw.png)

## what's next

my cpu can do math, logic, shifts, loops and function calls, so the plan is to stress test it with
real programs: SHA-256, snake, game of life. the assembler (`tmas`) is done, but writing those in
raw assembly still sounds like hell, so next is my own small language with a compiler for it
(`tmcc`) that spits out `.s` for `tmas`.

and what even is a cpu with no screen? so there'll be a VGA-style display too, where part of memory
maps straight to pixels. a few more instructions on the way as well: `srav`, `sltu`, `sltiu`,
`xori`, `lb`/`sb`, `addu`/`addiu`/`subu` and `syscall`.

## want to help?

please do. issues tagged
[good first issue](https://github.com/eclipsu/tiny-mips-cpu/labels/good%20first%20issue) are small
and self-contained, [help wanted](https://github.com/eclipsu/tiny-mips-cpu/labels/help%20wanted) is
for the bigger stuff. drop a comment on one before you start so two people don't build the same
thing.

the only real rule is the one from the top: the cpu does its math on the bits. tests can use normal
C++ to figure out the expected answer, that's fine.

adding an instruction touches the same files every time: `src/decode.hpp` and `src/decode.cpp`
(enum, opcode/funct, mnemonic, disassembly), `src/control.cpp` (control signals), `src/cpu.cpp`
and `src/pipeline.cpp` (if the datapath treats it differently), then tests in `test_decode`,
`test_control`, `test_cpu` and `test_pipeline` plus its name in `tests/names.hpp`. run
`git show --stat 6702d9b` to see the whole thing done for `sllv`/`srlv`.

make a branch, open a PR against `main`, and make sure `make test` passes. CI runs it again anyway.
