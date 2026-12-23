# tiny-mips-cpu

A 32-bit MIPS CPU written in C++17, in two versions: a single-cycle CPU and a 5-stage pipelined
CPU (IF, ID, EX, MEM, WB) with forwarding, load-use stalls and branch flushes. Everything is
done on the bits, the way the hardware does it: the ALU, the decoder, and the shift-and-add
multiplier and restoring divider.

It implements a subset of MIPS I, following the CE230 Computer Systems lectures (Lectures 14,
18, 19, 21 and 22) and Patterson & Hennessy.

**Live visualizer:** [mips.shrestharajeev.com.np](https://mips.shrestharajeev.com.np/)

## The pipeline

`PipelineCpu::clock()` advances all five stages by one cycle. Up to five instructions are in
flight at once, so everything a later stage needs (control signals, register values, the ALU
result) travels with the instruction in the pipeline registers `IF/ID`, `ID/EX`, `EX/MEM` and
`MEM/WB`. A `valid` bit marks bubbles.

- **Forwarding.** When an instruction in EX needs a register that an older instruction hasn't
  written back yet, the value comes straight from `EX/MEM` or `MEM/WB` (newest first). This
  covers the ALU operands, the shift amount, `sw`'s store data, and `mult`/`div`.
- **Load-use stalls.** A value loaded by `lw` doesn't exist until MEM, so it can't be forwarded
  to the very next instruction. The hazard unit holds the PC and `IF/ID` for one cycle and puts a
  bubble into `ID/EX`.
- **Branches and jumps** are resolved in EX, predicting "not taken". When one is taken, the two
  instructions fetched behind it are flushed. There are no delay slots.
- **Register file timing.** Write-back runs before decode within a cycle, which models "write in
  the first half, read in the second half". Two `nop`s between dependent instructions are enough
  even without forwarding.
- `mfhi`, `mflo` and `jal`'s link address are chosen in EX, so forwarding handles them like
  any other result.

A load-use stall, cycle by cycle (6 instructions, 11 cycles, CPI 1.83):

```
cycle                  0   1   2   3   4   5   6   7   8   9   10
addi $t0, $zero, 5     IF  ID  EX  MEM WB
addi $t1, $zero, 7         IF  ID  EX  MEM WB
add  $t2, $t0, $t1             IF  ID  EX  MEM WB              <- $t0, $t1 forwarded
sw   $t2, 256($zero)               IF  ID  EX  MEM WB          <- $t2 forwarded
lw   $t3, 256($zero)                   IF  ID  EX  MEM WB
add  $t4, $t3, $t3                         IF  ID  ID  EX  MEM WB   <- waits 1 cycle for $t3
```

## Testing against the single-cycle CPU

The single-cycle `Cpu` is the reference. Every pipeline test runs the same program on both CPUs
and checks that every register, HI, LO and the memory words it touched end up identical. The
tests cover forwarding with no `nop`s, load-use stalls, back-to-back branches, loops,
`jal`/`jr`, and multiply/divide results read right away with `mfhi`/`mflo`.

## Supported instructions

| Format | Instructions |
|---|---|
| R | `add` `sub` `and` `or` `xor` `nor` `slt` `sll` `srl` `sra` `sllv` `srlv` `jr` |
| R (HI/LO) | `mult` `multu` `div` `divu` `mfhi` `mflo` |
| I | `addi` `slti` `andi` `ori` `lui` `lw` `sw` `beq` `bne` |
| J | `j` `jal` |

## Bit-level implementation

The ALU and decoder work on the bits directly: subtraction and comparisons are built from
addition, XOR and the sign bit instead of C++'s `-` and `<`, and instruction fields come out
with shifts and masks.

**Subtraction** is addition of the two's complement (invert, add one):

```cpp
case AluOp::Sub:
    value = a + (~b + 1);
    break;
```

**Signed less-than** takes the sign bit of `a - b` and corrects it when the subtraction overflows.
Overflow happens when `a` and `b` have different signs and the result's sign differs from `a`:

```cpp
case AluOp::Slt: {
    std::int32_t difference = a + (~b + 1);
    std::int32_t v = ((a ^ b) & (a ^ difference)) >> 31;
    value = ((difference >> 31) ^ v) & 1;
    break;
}
```

**Unsigned less-than** computes the borrow out of bit 31:

```cpp
case AluOp::Sltu: {
    std::uint32_t difference = a + (~b + 1);
    value = ((~a & b) | (~(a ^ b) & difference)) >> 31;
    break;
}
```

**Arithmetic shift right** does a logical shift, then fills the vacated top bits with copies of the sign bit:

```cpp
case AluOp::Sra: {
    std::uint32_t is_negative = (a >> 31) & 1;
    std::uint32_t shamt = b & 31;
    std::uint32_t fill = is_negative ? ~(0xFFFFFFFFu >> shamt) : 0u;
    value = (a >> shamt) | fill;
    break;
}
```

**Decoding** pulls each field out of the 32-bit word with a shift and a mask:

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

**Multiply and divide** never use `*` or `/`. `mult`/`multu` run the refined shift-and-add
multiplier and `div`/`divu` the restoring divider (Lecture 14), 32 iterations each, into HI and
LO. Both can be stepped one iteration at a time (`refined_mul_step`, `refined_div_step`).

Full source: [`src/alu.cpp`](src/alu.cpp), [`src/decode.cpp`](src/decode.cpp),
[`src/pipeline.cpp`](src/pipeline.cpp), [`src/multiplier.cpp`](src/multiplier.cpp),
[`src/divider.cpp`](src/divider.cpp).

## Build and test

Requires a C++17 compiler and CMake 3.16 or newer. No test framework: `tests/check.hpp` is a
small harness that prints one line per check.

```bash
make test                    # run every unit, then list the ones that failed
make pipeline                # run one unit (also: regfile, memory, alu, multiplier, divider, decode, control, cpu)
make probe WORD=0x8E080004   # print every field decode() returns
```

Output looks like this; a failure shows what was expected and what came back:

```
-- 2. I-type: bne $t1, $zero, -6 = 0x1520FFFA (Lecture 19, Q6) --
  PASS  op is bne
  PASS  rs is 9 ($t1)
  FAIL  imm 0xFFFA sign-extends to -6
        expected: -6
        actual:   65530

Decode: 30 passed, 1 failed
```

GitHub Actions (`.github/workflows/tests.yml`) runs each unit as its own job.

## Layout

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
tests/          unit tests, one program per unit (check.hpp is the harness)
tools/          probe_decode: command-line decoder (make probe)
docs/           screenshots
```

## Notes on the model

- A subset of MIPS I. Unlike real MIPS I there are no branch or load delay slots: taken branches
  flush, and load-use hazards stall, as in Patterson & Hennessy.
- Addresses are byte addresses. Word accesses must be 4-byte aligned. Memory is big-endian.
- Overflow on `add`, `addi` and `sub` wraps around. The trapping forms are not modeled.
- Divide by zero doesn't trap or crash, like real MIPS (the result is undefined).
- Floating-point arithmetic (Lecture 18, slides 2-6) is out of scope.

## Visualizer

The visualizer is a separate project that runs this C++ code in the browser, compiled to
WebAssembly. It draws only what the CPU reports each cycle: the pipelined and single-cycle
datapaths, a pipeline chart, the multiplier and divider step by step, and an instruction decoder.
Try it at [mips.shrestharajeev.com.np](https://mips.shrestharajeev.com.np/).

![Datapath running add](docs/screenshots/datapath-add.png)

![I-type load word in the decoder](docs/screenshots/i-type-lw.png)

## Next

- An assembler (`tmas`): MIPS assembly text to machine words, with labels
- More instructions: `srav`, `sltu`, `sltiu`, `xori`, `lb`/`sb`, `syscall`
- A compiler for a small subset of C, and a memory-mapped screen
