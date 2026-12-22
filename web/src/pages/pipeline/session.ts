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
}

/** Registers panel: 32 registers, HI and LO; the ones the last cycle changed are marked. */
export function renderRegs(into: HTMLElement, core: Core, session: Session): void {
  const now = session.regs();
  const names = [...Array.from({ length: 32 }, (_, r) => core.registerName(r)), "HI", "LO"];
  into.replaceChildren(
    ...now.map((v, i) => {
      const cell = el("div", "reg");
      if (session.traces.length > 0 && v !== session.regsBefore[i]) cell.classList.add("changed");
      cell.append(el("span", "n", names[i]!), el("span", "v", hex8(v)));
      cell.title = `${names[i]} = ${v | 0}`;
      return cell;
    }),
  );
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
