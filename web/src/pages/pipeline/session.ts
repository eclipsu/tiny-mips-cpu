// Shared by the two pipeline pages (the hardware figure and the cycle chart): the demo programs,
// and one mips::PipelineCpu (WebAssembly) clocked a cycle at a time, with Back done by replaying.

import type { Core, PipeMachine, PipeSlot, PipeTrace } from "../../shared/core";

// No nops: the hardware has to handle every hazard by itself.
export const PROGRAMS: { name: string; source: string }[] = [
  {
    name: "forwarding and a load-use stall",
    source: `0x20080005  # addi $t0, $zero, 5
0x20090007  # addi $t1, $zero, 7
0x01095020  # add  $t2, $t0, $t1      forwarded from EX/MEM and MEM/WB
0xAC0A0100  # sw   $t2, 0x100($zero)  store data forwarded
0x8C0B0100  # lw   $t3, 0x100($zero)
0x016B6020  # add  $t4, $t3, $t3      needs lw's data: 1 stall`,
  },
  {
    name: "loop: sum 3 + 2 + 1 (flushes)",
    source: `0x20080003  # addi $t0, $zero, 3      counter
0x20090000  # addi $t1, $zero, 0      sum
0x01284820  # add  $t1, $t1, $t0      loop:
0x2108FFFF  # addi $t0, $t0, -1
0x1500FFFD  # bne  $t0, $zero, loop   taken: 2 bubbles
0xAC090100  # sw   $t1, 0x100($zero)`,
  },
  {
    name: "call and return (jal, jr)",
    source: `0x20040006  # addi $a0, $zero, 6
0x0C000005  # jal  0x14               double($a0)
0xAC020100  # sw   $v0, 0x100($zero)
0x08000007  # j    0x1C               skip the function
0x00000000  # nop
0x00841020  # add  $v0, $a0, $a0      0x14: double
0x03E00008  # jr   $ra`,
  },
  {
    name: "multiply, then mflo right away",
    source: `0x20080006  # addi  $t0, $zero, 6
0x20090007  # addi  $t1, $zero, 7
0x01090018  # mult  $t0, $t1          HI:LO = 42
0x00005012  # mflo  $t2
0x014A5820  # add   $t3, $t2, $t2     mflo's result forwarded`,
  },
  {
    name: "logic and shifts",
    source: `0x3C081234  # lui  $t0, 0x1234
0x35085678  # ori  $t0, $t0, 0x5678
0x00084900  # sll  $t1, $t0, 4
0x01095024  # and  $t2, $t0, $t1
0x0128582A  # slt  $t3, $t1, $t0
0x280CFFFF  # slti $t4, $zero, -1`,
  },
  {
    name: "divide: quotient and remainder",
    source: `0x200CFFF9  # addi  $t4, $zero, -7
0x200D0002  # addi  $t5, $zero, 2
0x018D001A  # div   $t4, $t5          LO = -3, HI = -1
0x00007012  # mflo  $t6
0x00007810  # mfhi  $t7`,
  },
];

export const MEM_BYTES = 4096;
export const MAX_CYCLES = 400;
export const STAGES = ["IF", "ID", "EX", "MEM", "WB"] as const;

export const addr = (v: number) => "0x" + (v >>> 0).toString(16).toUpperCase();
export const hex8 = (v: number) => "0x" + (v >>> 0).toString(16).toUpperCase().padStart(8, "0");
export const dec = (v: number) => String(v | 0);

export const slotsOf = (t: PipeTrace): PipeSlot[] => [t.if_stage, t.id_stage, t.ex_stage, t.mem_stage, t.wb_stage];

export type Parsed = { ok: true; words: number[] } | { ok: false; error: string };

export function parseProgram(src: string): Parsed {
  const words: number[] = [];
  const lines = src.split("\n");
  for (let i = 0; i < lines.length; i++) {
    const t = lines[i]!.replace(/#.*/, "").trim().replace(/_/g, "").toLowerCase();
    if (!t) continue;
    const body = t.startsWith("0x") ? t.slice(2) : t;
    if (!/^[0-9a-f]{1,8}$/.test(body)) return { ok: false, error: `Line ${i + 1}: expected a hex word, got "${t}".` };
    words.push(parseInt(body, 16) >>> 0);
  }
  if (words.length === 0) return { ok: false, error: "The program is empty." };
  if (words.length * 4 > MEM_BYTES / 2) return { ok: false, error: "Too long for memory." };
  return { ok: true, words };
}

export function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls = "", text = ""): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text) e.textContent = text;
  return e;
}

/** One loaded program on one PipelineCpu. */
export class Session {
  program: number[] = [];
  traces: PipeTrace[] = [];
  /** Registers, HI and LO before the last cycle (to highlight what changed). */
  regsBefore: number[] = [];
  error = "";
  /** A cycle stalled or flushed but its CycleTrace said neither (trace.stall / trace.flush unset). */
  flagsMissing = false;
  private machine: PipeMachine | null = null;
  private asmCache = new Map<number, string>();

  constructor(
    private core: Core,
    /** Called after every cycle, including the ones replayed by back(). */
    private onCycle: (t: PipeTrace, prev: PipeTrace | null) => void = () => {},
    /** Called when the machine restarts from cycle 0. */
    private onReset: () => void = () => {},
  ) {}

  asm(word: number): string {
    let s = this.asmCache.get(word);
    if (s === undefined) {
      s = this.core.decode(word).disassembly;
      this.asmCache.set(word, s);
    }
    return s;
  }

  get last(): PipeTrace | null {
    return this.traces[this.traces.length - 1] ?? null;
  }

  inProgram(pc: number): boolean {
    return pc < this.program.length * 4;
  }

  load(words: number[]): void {
    this.program = words;
    this.reset();
  }

  /** Restart, then run `cycles` cycles. */
  reset(cycles = 0): void {
    this.machine?.dispose();
    this.machine = this.core.newPipeline(MEM_BYTES);
    this.program.forEach((w, i) => this.machine!.writeWord(i * 4, w));
    this.traces = [];
    this.error = "";
    this.flagsMissing = false;
    this.onReset();
    this.regsBefore = this.regs();
    for (let i = 0; i < cycles && !this.error; i++) this.clock();
  }

  back(): void {
    this.reset(Math.max(0, this.traces.length - 1));
  }

  clock(): void {
    if (!this.machine || this.error || this.traces.length >= MAX_CYCLES) return;
    this.regsBefore = this.regs();
    const t = this.machine.clock();
    if (t.error) {
      this.error = t.error;
      return;
    }
    const prev = this.last;
    if (prev) {
      // ID keeps its instruction only in a stall; ID gets a bubble only after a flush.
      const held = prev.id_stage.valid && t.id_stage.valid && prev.id_stage.pc === t.id_stage.pc;
      if (held && !prev.stall) this.flagsMissing = true;
      if (prev.if_stage.valid && !t.id_stage.valid && !prev.flush) this.flagsMissing = true;
    }
    this.traces.push(t);
    this.onCycle(t, prev);
  }

  /** $0..$31, then HI and LO. */
  regs(): number[] {
    const m = this.machine;
    const out: number[] = [];
    for (let r = 0; r < 32; r++) out.push(m ? m.reg(r) : 0);
    out.push(m ? m.hi() : 0, m ? m.lo() : 0);
    return out;
  }

  /** Everything fetched from the program has left the pipeline, and IF is past the end. */
  finished(): boolean {
    const t = this.last;
    if (!t || !this.machine) return false;
    if (this.inProgram(this.machine.pc()) || this.inProgram(t.if_stage.pc)) return false;
    return slotsOf(t)
      .slice(1)
      .every((s) => !s.valid || !this.inProgram(s.pc));
  }

  canClock(): boolean {
    return !this.error && this.traces.length < MAX_CYCLES;
  }

  readWord(a: number): number {
    return this.machine ? this.machine.readWord(a) : 0;
  }
}

/** What the register and memory panels show for one cycle, from either CPU. */
export interface PanelState {
  /** $0..$31, HI, LO now, and before the last cycle. */
  regs: number[];
  regsBefore: number[];
  /** Register indexes read / written this cycle (32 = HI, 33 = LO). */
  read: Set<number>;
  written: Set<number>;
  readWord: (a: number) => number;
  inProgram: (a: number) => boolean;
  asm: (w: number) => string;
  /** Word fetched this cycle, and the word lw / sw touched. */
  fetch: number | null;
  access: { addr: number; kind: "read" | "write" } | null;
}

/** Registers rs / rt an instruction really reads (shifts don't read rs, I-type writes rt, ...). */
export function regsRead(core: Core, word: number): number[] {
  const d = core.decode(word);
  const c = core.control(word);
  const out: number[] = [];
  if (d.format === "Unknown") return out;
  const shift = d.mnemonic === "sll" || d.mnemonic === "srl" || d.mnemonic === "sra";
  if (!(c.jump && !c.jump_reg) && !c.from_hi && !c.from_lo) {
    if (!shift && d.mnemonic !== "lui") out.push(d.rs);
    if ((d.format === "R" && !c.jump_reg) || c.branch || c.mem_write) out.push(d.rt);
  }
  if (c.from_hi) out.push(32);
  if (c.from_lo) out.push(33);
  return out.filter((r) => r !== 0);
}

/** Panel state for the pipelined CPU: ID reads, WB writes, IF fetches, MEM loads or stores. */
export function pipelinePanels(core: Core, session: Session): PanelState {
  const t = session.last;
  const regs = session.regs();
  const read = new Set<number>(t && t.id_stage.valid ? regsRead(core, t.id_stage.word) : []);
  const written = new Set<number>();
  if (t?.wb_write) written.add(t.wb_dest);
  if (t && regs[32] !== session.regsBefore[32]) written.add(32);
  if (t && regs[33] !== session.regsBefore[33]) written.add(33);
  let access: PanelState["access"] = null;
  if (t && t.mem_stage.valid) {
    const c = core.control(t.mem_stage.word);
    if (c.mem_read || c.mem_write) access = { addr: t.mem_addr, kind: c.mem_write ? "write" : "read" };
  }
  return {
    regs,
    regsBefore: session.regsBefore,
    read,
    written,
    readWord: (a) => session.readWord(a),
    inProgram: (a) => session.inProgram(a),
    asm: (w) => session.asm(w),
    fetch: t ? t.if_stage.pc : null,
    access,
  };
}

/** Registers panel: 32 registers, HI and LO, marking what this cycle read and wrote. */
export function renderRegs(into: HTMLElement, core: Core, p: PanelState): void {
  const names = [...Array.from({ length: 32 }, (_, r) => core.registerName(r)), "HI", "LO"];
  into.replaceChildren(
    ...p.regs.map((v, i) => {
      const cell = el("div", "reg");
      const written = p.written.has(i);
      const read = !written && p.read.has(i);
      cell.classList.toggle("written", written);
      cell.classList.toggle("read", read);
      cell.append(el("span", "n", names[i]!), el("span", "v", hex8(v)));
      cell.title = `${names[i]} = ${v | 0}` + (written ? " (written this cycle)" : read ? " (read this cycle)" : "");
      return cell;
    }),
  );
}

/** How many words the memory panel shows, from address 0 (where programs load). */
export const MEM_WORDS = 128;

/** Memory panel: words from 0x0, marking the fetched word and the word lw / sw touched. */
export function renderMem(into: HTMLElement, p: PanelState): void {
  let accessRow: HTMLElement | null = null;
  const rows: HTMLElement[] = [];
  for (let i = 0; i < MEM_WORDS; i++) {
    const a = i * 4;
    const v = p.readWord(a);
    const row = el("div", "mrow");
    if (p.inProgram(a)) row.classList.add("prog");
    let title = `${addr(a)}: ${hex8(v)}`;
    if (p.fetch === a) {
      row.classList.add("fetch");
      title += " (fetched this cycle)";
    }
    if (p.access && p.access.addr === a) {
      row.classList.add(p.access.kind === "write" ? "written" : "read");
      title += p.access.kind === "write" ? " (written by sw)" : " (read by lw)";
      accessRow = row;
    }
    const note = p.inProgram(a) ? p.asm(v) : v === 0 ? "" : dec(v);
    row.append(el("span", "a", addr(a)), el("span", "h", hex8(v)), el("span", "d", note));
    row.title = title;
    rows.push(row);
  }
  into.replaceChildren(...rows);

  // Keep the word lw / sw just touched in view, without scrolling the page itself.
  if (accessRow) {
    const top = accessRow.offsetTop - into.offsetTop;
    if (top < into.scrollTop || top > into.scrollTop + into.clientHeight - accessRow.offsetHeight) {
      into.scrollTop = Math.max(0, top - into.clientHeight / 2);
    }
  }
}

/**
 * "Cycle time [ ] ps" input for the title band. The value is remembered per CPU, so the
 * single-cycle and pipelined pages can keep different clocks.
 */
export function cycleTimeInput(key: string, defaultPs: number, onChange: () => void): { el: HTMLElement; ps: () => number } {
  const storeKey = `mips-cycle-ps:${key}`;
  let saved = defaultPs;
  try {
    const n = Number(localStorage.getItem(storeKey));
    if (n > 0) saved = n;
  } catch {
    /* storage blocked */
  }
  const label = el("label", "cycle-time");
  label.title = "Clock period: how long one cycle takes. Used to turn cycles into time.";
  const input = el("input");
  input.type = "number";
  input.min = "1";
  input.step = "1";
  input.inputMode = "numeric";
  input.value = String(saved);
  input.setAttribute("aria-label", "Cycle time in picoseconds");
  label.append("Cycle time ", input, " ps");
  let ps = saved;
  input.addEventListener("input", () => {
    const n = Math.round(Number(input.value));
    const ok = Number.isFinite(n) && n > 0;
    input.setAttribute("aria-invalid", String(!ok));
    if (!ok) return;
    ps = n;
    try {
      localStorage.setItem(storeKey, String(n));
    } catch {
      /* storage blocked */
    }
    onChange();
  });
  return { el: label, ps: () => ps };
}

/** "7 cycles × 200 ps = 1.4 ns" */
export function timeText(cycles: number, ps: number): string {
  const total = cycles * ps;
  const nice = total >= 1e6 ? `${+(total / 1e6).toFixed(3)} µs` : total >= 1000 ? `${+(total / 1000).toFixed(3)} ns` : `${total} ps`;
  return `${cycles} cycle${cycles === 1 ? "" : "s"} × ${ps} ps = ${nice}`;
}

/** Instruction memory listing; each line shows which stages hold it this cycle. */
export function renderListing(into: HTMLElement, session: Session): void {
  const where = new Map<number, string[]>();
  const t = session.last;
  if (t) {
    slotsOf(t).forEach((slot, s) => {
      if (!slot.valid) return;
      where.set(slot.pc, [...(where.get(slot.pc) ?? []), STAGES[s]!]);
    });
  }
  into.replaceChildren(
    ...session.program.map((w, i) => {
      const pc = i * 4;
      const li = el("li");
      const stages = where.get(pc);
      if (stages) li.classList.add("active");
      li.append(el("span", "mark", stages ? stages.join(" ") : ""), el("span", "a", addr(pc)), el("span", "w", hex8(w)), el("span", "asm", session.asm(w)));
      return li;
    }),
  );
}

/** One sentence on what the hazard hardware did this cycle, or "" if nothing. */
export function hazardText(session: Session, t: PipeTrace): string {
  const parts: string[] = [];
  if (t.stall) {
    parts.push(
      `Stall: ${session.asm(t.ex_stage.word)} is a load and ${session.asm(t.id_stage.word)} needs its result. ` +
        "ID waits one cycle and a bubble goes into EX.",
    );
  }
  if (t.flush) {
    parts.push(`Flush: ${session.asm(t.ex_stage.word)} changes the PC to ${addr(t.next_pc)}. The 2 instructions fetched after it are thrown away.`);
  }
  return parts.join(" ");
}

/** Shared toolbar wiring: Back, Clock, Run, Reset, program select, program editor, keys. */
export interface Controls {
  render: () => void;
  stopRun: () => void;
}

export function wireControls(
  $: <T extends HTMLElement>(id: string) => T,
  session: Session,
  render: () => void,
  runMs: number,
): Controls {
  const select = $<HTMLSelectElement>("programs");
  const backBtn = $<HTMLButtonElement>("back");
  const stepBtn = $<HTMLButtonElement>("step");
  const runBtn = $<HTMLButtonElement>("run");
  const resetBtn = $<HTMLButtonElement>("reset");
  const source = $<HTMLTextAreaElement>("source");
  const sourceError = $("source-error");
  let timer = 0;

  PROGRAMS.forEach((p, i) => select.append(new Option(p.name, String(i))));
  select.append(new Option("custom", "custom"));

  const fullRender = () => {
    render();
    backBtn.disabled = session.traces.length === 0;
    stepBtn.disabled = !session.canClock();
    runBtn.disabled = (!session.canClock() || session.finished()) && !timer;
  };

  function stopRun(): void {
    clearInterval(timer);
    timer = 0;
    runBtn.setAttribute("aria-pressed", "false");
    runBtn.textContent = "Run";
  }

  function load(words: number[]): void {
    stopRun();
    source.value = words.map((w, i) => `${hex8(w)}  # ${addr(i * 4)}: ${session.asm(w)}`).join("\n");
    session.load(words);
    fullRender();
  }

  stepBtn.addEventListener("click", () => {
    stopRun();
    session.clock();
    fullRender();
  });
  backBtn.addEventListener("click", () => {
    stopRun();
    session.back();
    fullRender();
  });
  resetBtn.addEventListener("click", () => {
    stopRun();
    session.reset();
    fullRender();
  });
  runBtn.addEventListener("click", () => {
    if (timer) {
      stopRun();
      fullRender();
      return;
    }
    runBtn.setAttribute("aria-pressed", "true");
    runBtn.textContent = "Pause";
    timer = window.setInterval(() => {
      session.clock();
      if (!session.canClock() || session.finished()) stopRun();
      fullRender();
    }, runMs);
  });
  select.addEventListener("change", () => {
    if (select.value === "custom") return;
    const p = parseProgram(PROGRAMS[Number(select.value)]!.source);
    if (p.ok) load(p.words);
  });
  $("load").addEventListener("click", () => {
    const p = parseProgram(source.value);
    if (!p.ok) {
      sourceError.textContent = p.error;
      return;
    }
    sourceError.textContent = "";
    select.value = "custom";
    load(p.words);
  });
  document.addEventListener("keydown", (e) => {
    if (e.target instanceof HTMLInputElement || e.target instanceof HTMLTextAreaElement || e.target instanceof HTMLSelectElement) return;
    if (e.metaKey || e.ctrlKey || e.altKey) return;
    if (e.key === "s" && !stepBtn.disabled) stepBtn.click();
    else if (e.key === "b" && !backBtn.disabled) backBtn.click();
    else if (e.key === "r" && !runBtn.disabled) runBtn.click();
  });

  const first = parseProgram(PROGRAMS[0]!.source);
  if (first.ok) load(first.words);
  return { render: fullRender, stopRun };
}
