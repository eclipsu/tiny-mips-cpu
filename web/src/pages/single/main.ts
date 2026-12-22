// Datapath page, single-cycle: step a program through mips::Cpu (WebAssembly), one instruction per
// (long) cycle. Drawn with the same figure as the pipelined page, minus the pipeline hardware, so
// the two CPUs can be compared side by side. Every value comes from Cpu::step()'s StepTrace.

import "../../styles/base.css";
import "../pipeline/pipeline.css";
import "../pipedp/pipedp.css";

import { loadCore, type Core, type Machine, type PipeTrace, type Trace } from "../../shared/core";
import { modeToggle, navLinks, showLoadError } from "../../shared/frame";
import { setupTour } from "../../shared/tour";
import { createFigure, type FigView } from "../pipedp/figure";
import {
  addr,
  cycleTimeInput,
  el,
  hex8,
  MEM_BYTES,
  parseProgram,
  PROGRAMS,
  regsRead,
  renderMem,
  renderRegs,
  timeText,
  type PanelState,
} from "../pipeline/session";
import { SINGLE_TOUR } from "../pipedp/tours";

const RUN_MS = 1300;
const PHASE_MS = 170;
const MAX_STEPS = 400;
const reducedMotion = () => matchMedia("(prefers-reduced-motion: reduce)").matches;

async function main(): Promise<void> {
  const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;
  const stage = $("stage");
  const toolbar = $("toolbar");
  const nav = navLinks("datapath");
  if (nav) toolbar.prepend(nav);
  toolbar.querySelector(".name")!.after(modeToggle("single"));

  let core: Core;
  try {
    core = await loadCore();
  } catch (err) {
    showLoadError(stage, err);
    return;
  }

  const select = $<HTMLSelectElement>("programs");
  const backBtn = $<HTMLButtonElement>("back");
  const stepBtn = $<HTMLButtonElement>("step");
  const runBtn = $<HTMLButtonElement>("run");
  const resetBtn = $<HTMLButtonElement>("reset");
  const source = $<HTMLTextAreaElement>("source");
  const sourceError = $("source-error");
  const status = $("status");
  const notice = $("notice");
  const listing = $("listing");
  const regsEl = $("regs");
  const memEl = $("mem");
  const figure = createFigure();
  $("figure").append(figure.svg);

  const cycleTime = cycleTimeInput("single", 800, () => render());
  select.closest("label")!.after(cycleTime.el);

  // ---- State ----
  let machine: Machine | null = null;
  let program: number[] = [];
  let traces: Trace[] = [];
  let regsBefore: number[] = [];
  let error = "";
  /** How far the last instruction has been drawn: 0 = IF ... 4 = WB. */
  let reached = 4;
  let anim: number[] = [];
  let timer = 0;

  const last = () => traces[traces.length - 1] ?? null;
  const inProgram = (a: number) => a < program.length * 4;
  const finished = () => !!machine && !inProgram(machine.pc());
  const canStep = () => !!machine && !error && !finished() && traces.length < MAX_STEPS;

  const asmCache = new Map<number, string>();
  const asm = (w: number) => {
    let s = asmCache.get(w);
    if (s === undefined) asmCache.set(w, (s = core.decode(w).disassembly));
    return s;
  };

  function regs(): number[] {
    const out: number[] = [];
    for (let r = 0; r < 32; r++) out.push(machine ? machine.reg(r) : 0);
    out.push(machine ? machine.hi() : 0, machine ? machine.lo() : 0);
    return out;
  }

  // ---- Machine ----

  function reset(steps = 0): void {
    stopAnim();
    machine?.dispose();
    machine = core.newMachine(MEM_BYTES);
    program.forEach((w, i) => machine!.writeWord(i * 4, w));
    traces = [];
    error = "";
    regsBefore = regs();
    for (let i = 0; i < steps && canStep(); i++) stepOnce();
    reached = 4;
  }

  function stepOnce(): void {
    if (!machine || !canStep()) return;
    regsBefore = regs();
    const t = machine.step();
    if (t.error) {
      error = t.error;
      return;
    }
    traces.push(t);
  }

  /** Run one instruction and draw it stage by stage, like the phases of one long cycle. */
  function step(animate: boolean): void {
    stopAnim();
    stepOnce();
    if (!animate || reducedMotion()) {
      reached = 4;
      render();
      return;
    }
    reached = 0;
    render();
    for (let p = 1; p <= 4; p++) {
      anim.push(
        window.setTimeout(() => {
          reached = p;
          render();
        }, p * PHASE_MS),
      );
    }
  }

  function stopAnim(): void {
    anim.forEach(clearTimeout);
    anim = [];
  }

  // ---- Views ----

  /** The single-cycle StepTrace in the shape the shared figure reads. */
  function view(): FigView | null {
    const tr = last();
    if (!tr || !machine) return null;
    const d = core.decode(tr.raw);
    const c = tr.ctrl;
    const sv = { pc: tr.pc, word: tr.raw, d, c: core.control(tr.raw), inProgram: inProgram(tr.pc) };
    const slot = { valid: true, pc: tr.pc, word: tr.raw };
    const t: PipeTrace = {
      cycle: traces.length - 1,
      if_stage: slot,
      id_stage: slot,
      ex_stage: slot,
      mem_stage: slot,
      wb_stage: slot,
      stall: false,
      flush: false,
      next_pc: tr.next_pc,
      id_rs: tr.rs_value,
      id_rt: tr.rt_value,
      ex_result: c.link || c.from_hi || c.from_lo ? tr.reg_value : tr.alu_result,
      mem_addr: tr.mem_addr,
      mem_wdata: tr.rt_value,
      mem_rdata: tr.mem_data,
      wb_write: reached >= 4 && tr.reg_written && tr.reg_dest !== 0,
      wb_dest: tr.reg_dest,
      wb_value: tr.reg_value,
      error: "",
    };
    return {
      mode: "single",
      t,
      st: [0, 1, 2, 3, 4].map((i) => (i <= reached ? sv : null)),
      redirect: reached >= 2 && (tr.branch_taken || c.jump),
      hi: machine.hi(),
      lo: machine.lo(),
      hiloWritten: reached >= 2 && tr.hilo_written,
      asm,
      regName: (r) => core.registerName(r),
    };
  }

  function panels(): PanelState {
    const tr = last();
    const read = new Set<number>(tr ? regsRead(core, tr.raw) : []);
    const written = new Set<number>();
    if (tr?.reg_written && tr.reg_dest !== 0) written.add(tr.reg_dest);
    if (tr?.hilo_written) written.add(32).add(33);
    return {
      regs: regs(),
      regsBefore,
      read,
      written,
      readWord: (a) => (machine ? machine.readWord(a) : 0),
      inProgram,
      asm,
      fetch: tr ? tr.pc : null,
      access: tr && (tr.mem_read || tr.mem_write) ? { addr: tr.mem_addr, kind: tr.mem_write ? "write" : "read" } : null,
    };
  }

  function renderListing(): void {
    const pc = machine ? machine.pc() : 0;
    const ran = last()?.pc;
    listing.replaceChildren(
      ...program.map((w, i) => {
        const a = i * 4;
        const li = el("li");
        if (a === ran) li.classList.add("active");
        li.append(
          el("span", "mark", a === ran ? "ran" : a === pc ? "PC →" : ""),
          el("span", "a", addr(a)),
          el("span", "w", hex8(w)),
          el("span", "asm", asm(w)),
        );
        return li;
      }),
    );
  }

  function render(): void {
    figure.update(view());
    renderListing();
    const p = panels();
    renderRegs(regsEl, core, p);
    renderMem(memEl, p);

    notice.hidden = !error;
    notice.textContent = error ? `step() threw: ${error}` : "";

    const tr = last();
    const n = traces.length;
    const parts: (string | Node)[] = [];
    if (!tr) {
      parts.push(el("span", "", "Cycle —"), el("span", "muted", "  ·  Press Step (S) to run the first instruction."));
    } else {
      parts.push(el("span", "", `Cycle ${n - 1}: ${asm(tr.raw)}`), el("span", "muted", `  ·  ${timeText(n, cycleTime.ps())}`));
      if (finished()) parts.push(el("span", "muted", "  ·  "), `Finished: ${n} instructions, CPI 1.00.`);
    }
    status.replaceChildren(...parts);

    backBtn.disabled = n === 0;
    stepBtn.disabled = !canStep();
    runBtn.disabled = !canStep() && !timer;
  }

  // ---- Controls ----

  function stopRun(): void {
    clearInterval(timer);
    timer = 0;
    runBtn.setAttribute("aria-pressed", "false");
    runBtn.textContent = "Run";
  }

  function load(words: number[]): void {
    stopRun();
    program = words;
    source.value = words.map((w, i) => `${hex8(w)}  # ${addr(i * 4)}: ${asm(w)}`).join("\n");
    reset();
    render();
  }

  PROGRAMS.forEach((p, i) => select.append(new Option(p.name, String(i))));
  select.append(new Option("custom", "custom"));

  stepBtn.addEventListener("click", () => {
    stopRun();
    step(true);
  });
  backBtn.addEventListener("click", () => {
    stopRun();
    reset(Math.max(0, traces.length - 1));
    render();
  });
  resetBtn.addEventListener("click", () => {
    stopRun();
    reset();
    render();
  });
  runBtn.addEventListener("click", () => {
    if (timer) {
      stopRun();
      render();
      return;
    }
    runBtn.setAttribute("aria-pressed", "true");
    runBtn.textContent = "Pause";
    step(true);
    timer = window.setInterval(() => {
      if (!canStep()) {
        stopRun();
        render();
        return;
      }
      step(true);
    }, RUN_MS);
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
  setupTour("single", SINGLE_TOUR, toolbar);
}

void main();
