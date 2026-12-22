// Loads the C++ core (WebAssembly) once and gives pages a typed handle to it.
// All emulator logic lives in C++; this file only adapts the types.

import createModule, {
  type DecodedWord as RawDecodedWord,
  type Control as RawControl,
  type Trace as RawTrace,
  type MulState as RawMulState,
  type DivState as RawDivState,
  type HiLo as RawHiLo,
  type PipeTrace as RawPipeTrace,
  type PipeSlot as RawPipeSlot,
  type MainModule,
} from "../wasm/mipscore.mjs";

export type Format = "R" | "I" | "J" | "Unknown";

/** What mips::decode() returns for one word (see src/decode.hpp). */
export interface DecodedWord {
  raw: number;
  format: Format;
  op: number;
  mnemonic: string;
  opcode: number;
  rs: number;
  rt: number;
  rd: number;
  shamt: number;
  funct: number;
  imm_sext: number;
  imm_zext: number;
  target: number;
  disassembly: string;
}

/** mips::ControlSignals (see src/control.hpp), ALU operation as its name. */
export interface Control {
  reg_dst: boolean;
  alu_src: boolean;
  mem_read: boolean;
  mem_write: boolean;
  mem_to_reg: boolean;
  reg_write: boolean;
  branch: boolean;
  jump: boolean;
  jump_reg: boolean;
  link: boolean;
  /** mult / multu / div / divu: write HI and LO. */
  hilo_write: boolean;
  /** mfhi: write-back value comes from HI. */
  from_hi: boolean;
  /** mflo: write-back value comes from LO. */
  from_lo: boolean;
  alu_op: string;
}

/** mips::StepTrace from Cpu::step() (see src/cpu.hpp). `error` is set if step() threw. */
export interface Trace {
  /** Word at the PC before step(), read by the bindings (not part of StepTrace). */
  fetched: number;
  pc: number;
  raw: number;
  ctrl: Control;
  rs_value: number;
  rt_value: number;
  alu_a: number;
  alu_b: number;
  alu_result: number;
  alu_zero: boolean;
  mem_read: boolean;
  mem_write: boolean;
  mem_addr: number;
  mem_data: number;
  reg_written: boolean;
  reg_dest: number;
  reg_value: number;
  branch_taken: boolean;
  next_pc: number;
  /** StepTrace.hilo_written: this instruction wrote HI and LO. */
  hilo_written: boolean;
  /** HI and LO after the step, read from the Cpu by the bindings. */
  hi: number;
  lo: number;
  error: string;
}

/** A mips::Cpu living in WebAssembly. Call dispose() when done with it. */
export interface Machine {
  readonly memSize: number;
  pc(): number;
  setPc(pc: number): void;
  reg(r: number): number;
  setReg(r: number, value: number): void;
  hi(): number;
  lo(): number;
  setHi(value: number): void;
  setLo(value: number): void;
  readWord(addr: number): number;
  writeWord(addr: number, value: number): boolean;
  step(): Trace;
  dispose(): void;
}

/** mips::RefinedMulState, the 64-bit product split into upper and lower 32 bits. */
export interface MulState {
  multiplicand: number;
  upper: number;
  lower: number;
}

/** mips::RefinedDivState, the 64-bit remainder register split into upper and lower 32 bits. */
export interface DivState {
  divisor: number;
  upper: number;
  lower: number;
}

/** What mult / multu / div / divu leave in HI and LO. */
export interface HiLo {
  hi: number;
  lo: number;
}

export type MulDivOp = "mult" | "multu" | "div" | "divu";

/** mips::CycleTrace::Slot: the instruction one stage held during a cycle. */
export interface PipeSlot {
  /** false: the stage held a bubble. */
  valid: boolean;
  pc: number;
  word: number;
}

/** mips::CycleTrace from PipelineCpu::clock() (see src/pipeline.hpp). `error` is set if clock() threw. */
export interface PipeTrace {
  cycle: number;
  if_stage: PipeSlot;
  id_stage: PipeSlot;
  ex_stage: PipeSlot;
  mem_stage: PipeSlot;
  wb_stage: PipeSlot;
  /** This cycle ID held its instruction (load-use) and a bubble went into EX. */
  stall: boolean;
  /** This cycle EX found a taken branch or a jump; the instructions in IF and ID are thrown away. */
  flush: boolean;
  /** PC after the clock edge. */
  next_pc: number;
  /** Register values ID read this cycle. */
  id_rs: number;
  id_rt: number;
  /** What EX produced this cycle (ALU result, or HI / LO / PC+4 for mfhi / mflo / jal). */
  ex_result: number;
  /** MEM this cycle: the address, the value sw stored, the value lw loaded. */
  mem_addr: number;
  mem_wdata: number;
  mem_rdata: number;
  /** WB this cycle: whether it wrote a register, which one, and the value. */
  wb_write: boolean;
  wb_dest: number;
  wb_value: number;
  error: string;
}

/** A mips::PipelineCpu living in WebAssembly. Call dispose() when done with it. */
export interface PipeMachine {
  readonly memSize: number;
  pc(): number;
  reg(r: number): number;
  hi(): number;
  lo(): number;
  readWord(addr: number): number;
  writeWord(addr: number, value: number): boolean;
  clock(): PipeTrace;
  dispose(): void;
}

export interface Core {
  decode(word: number): DecodedWord;
  /** Conventional register name, e.g. "$t0" for 8. */
  registerName(reg: number): string;
  /** mips::control_for() for the decoded word. */
  control(word: number): Control;
  newMachine(memBytes: number): Machine;
  newPipeline(memBytes: number): PipeMachine;
  /** refined_mul_init / refined_mul_step (src/multiplier.cpp). */
  mulInit(multiplicand: number, multiplier: number, nbits: number): MulState;
  mulStep(s: MulState, nbits: number): MulState;
  /** refined_div_init / refined_div_step (src/divider.cpp). */
  divInit(dividend: number, divisor: number, nbits: number): DivState;
  divStep(s: DivState, nbits: number): DivState;
  /** mips::mult / multu / div / divu. */
  hilo(op: MulDivOp, a: number, b: number): HiLo;
}

let corePromise: Promise<Core> | null = null;

export function loadCore(): Promise<Core> {
  if (!corePromise) corePromise = createModule().then(wrap);
  return corePromise;
}

function wrap(m: MainModule): Core {
  return {
    decode(word) {
      // >>> 0 keeps the value an unsigned 32-bit integer on the way in and out.
      const d: RawDecodedWord = m.decode(word >>> 0);
      return {
        ...d,
        raw: d.raw >>> 0,
        format: String(d.format) as Format,
        mnemonic: String(d.mnemonic),
        disassembly: String(d.disassembly),
      };
    },
    registerName: (reg) => m.registerName(reg),
    control: (word) => fixControl(m.control(word >>> 0)),
    mulInit: (a, b, n) => fixMul(m.mulInit(a >>> 0, b >>> 0, n)),
    mulStep: (st, n) => fixMul(m.mulStep(st, n)),
    divInit: (a, b, n) => fixDiv(m.divInit(a >>> 0, b >>> 0, n)),
    divStep: (st, n) => fixDiv(m.divStep(st, n)),
    hilo(op, a, b) {
      const r: RawHiLo = m[op](a >>> 0, b >>> 0);
      return { hi: r.hi >>> 0, lo: r.lo >>> 0 };
    },
    newMachine(memBytes) {
      const cpu = new m.Machine(memBytes);
      return {
        memSize: cpu.memSize(),
        pc: () => cpu.pc() >>> 0,
        setPc: (pc) => cpu.setPc(pc >>> 0),
        reg: (r) => cpu.reg(r) >>> 0,
        setReg: (r, v) => cpu.setReg(r, v >>> 0),
        hi: () => cpu.hi() >>> 0,
        lo: () => cpu.lo() >>> 0,
        setHi: (v) => cpu.setHi(v >>> 0),
        setLo: (v) => cpu.setLo(v >>> 0),
        readWord: (a) => cpu.readWord(a >>> 0) >>> 0,
        writeWord: (a, v) => cpu.writeWord(a >>> 0, v >>> 0),
        step: () => fixTrace(cpu.step()),
        dispose: () => cpu.delete(),
      };
    },
    newPipeline(memBytes) {
      const cpu = new m.PipeMachine(memBytes);
      return {
        memSize: cpu.memSize(),
        pc: () => cpu.pc() >>> 0,
        reg: (r) => cpu.reg(r) >>> 0,
        hi: () => cpu.hi() >>> 0,
        lo: () => cpu.lo() >>> 0,
        readWord: (a) => cpu.readWord(a >>> 0) >>> 0,
        writeWord: (a, v) => cpu.writeWord(a >>> 0, v >>> 0),
        clock: () => fixPipeTrace(cpu.clock()),
        dispose: () => cpu.delete(),
      };
    },
  };
}

function fixSlot(s: RawPipeSlot): PipeSlot {
  return { valid: s.valid, pc: s.pc >>> 0, word: s.word >>> 0 };
}

function fixPipeTrace(t: RawPipeTrace): PipeTrace {
  return {
    cycle: t.cycle,
    if_stage: fixSlot(t.if_stage),
    id_stage: fixSlot(t.id_stage),
    ex_stage: fixSlot(t.ex_stage),
    mem_stage: fixSlot(t.mem_stage),
    wb_stage: fixSlot(t.wb_stage),
    stall: t.stall,
    flush: t.flush,
    next_pc: t.next_pc >>> 0,
    id_rs: t.id_rs >>> 0,
    id_rt: t.id_rt >>> 0,
    ex_result: t.ex_result >>> 0,
    mem_addr: t.mem_addr >>> 0,
    mem_wdata: t.mem_wdata >>> 0,
    mem_rdata: t.mem_rdata >>> 0,
    wb_write: t.wb_write,
    wb_dest: t.wb_dest,
    wb_value: t.wb_value >>> 0,
    error: String(t.error),
  };
}

function fixMul(st: RawMulState): MulState {
  return { multiplicand: st.multiplicand >>> 0, upper: st.upper >>> 0, lower: st.lower >>> 0 };
}

function fixDiv(st: RawDivState): DivState {
  return { divisor: st.divisor >>> 0, upper: st.upper >>> 0, lower: st.lower >>> 0 };
}

function fixControl(c: RawControl): Control {
  return { ...c, alu_op: String(c.alu_op) };
}

function fixTrace(t: RawTrace): Trace {
  const u = (v: number) => v >>> 0;
  return {
    ...t,
    fetched: u(t.fetched),
    pc: u(t.pc),
    raw: u(t.raw),
    ctrl: fixControl(t.ctrl),
    rs_value: u(t.rs_value),
    rt_value: u(t.rt_value),
    alu_a: u(t.alu_a),
    alu_b: u(t.alu_b),
    alu_result: u(t.alu_result),
    mem_addr: u(t.mem_addr),
    mem_data: u(t.mem_data),
    reg_value: u(t.reg_value),
    next_pc: u(t.next_pc),
    hi: u(t.hi),
    lo: u(t.lo),
    error: String(t.error),
  };
}
