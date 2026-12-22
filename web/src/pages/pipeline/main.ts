// Pipeline chart page: clock a program through mips::PipelineCpu and draw the classic
// instructions × cycles diagram. Which instruction sits in each stage, and whether the cycle
// stalled or flushed, comes from the CycleTrace that PipelineCpu::clock() returns.

import "../../styles/base.css";
import "./pipeline.css";

import { loadCore, type Core, type PipeTrace } from "../../shared/core";
import { navLinks, showLoadError } from "../../shared/frame";
import { setupTour } from "../../shared/tour";
import { CHART_TOUR } from "../pipedp/tours";
import { addr, el, hazardText, cycleTimeInput, pipelinePanels, renderListing, renderMem, renderRegs, timeText, Session, slotsOf, STAGES, wireControls } from "./session";

const RUN_MS = 700;

// ---------- Following instructions through the pipeline ----------
// A program can run the same instruction more than once (loops), so each fetch gets its own row.
// From one cycle to the next every instruction moves one stage right, except:
//   stall: IF and ID keep theirs and EX gets a bubble;
//   flush: the instructions in IF and ID are thrown away.

interface Row {
  pc: number;
  word: number;
  /** cycle -> stage index (0 = IF ... 4 = WB) */
  cells: Map<number, number>;
  /** Cycle in which a flush threw this instruction away. */
  flushedAt: number | null;
}

interface Chart {
  rows: Row[];
  /** Row index in each stage during the last cycle, or null for a bubble. */
  inStage: (number | null)[];
  /** The trace and the row positions did not agree: stall/flush not reported. */
  mismatch: boolean;
}

function addCycle(chart: Chart, t: PipeTrace, prev: PipeTrace | null): void {
  const cycle = t.cycle;
  const p = (s: number): number | null => chart.inStage[s] ?? null;
  let next: (number | null)[];
  if (!prev) next = [null, null, null, null, null];
  else if (prev.stall) next = [p(0), p(1), null, p(2), p(3)];
  else if (prev.flush) {
    for (const r of [p(0), p(1)]) if (r !== null) chart.rows[r]!.flushedAt = cycle;
    next = [null, null, null, p(2), p(3)];
  } else next = [null, p(0), p(1), p(2), p(3)];

  slotsOf(t).forEach((slot, s) => {
    if (!slot.valid) {
      next[s] = null;
      return;
    }
    let r = next[s] ?? null;
    if (r === null || chart.rows[r]!.pc !== slot.pc) {
      // A stage that isn't IF should only ever hold something that came from its left.
      if (s > 0) chart.mismatch = true;
      chart.rows.push({ pc: slot.pc, word: slot.word, cells: new Map(), flushedAt: null });
      r = chart.rows.length - 1;
    }
    next[s] = r;
    chart.rows[r]!.cells.set(cycle, s);
  });
  chart.inStage = next;
}

// ---------- Page ----------

async function main(): Promise<void> {
  const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;
  const stage = $("stage");
  const nav = navLinks("chart");
  if (nav) $("toolbar").prepend(nav);

  let core: Core;
  try {
    core = await loadCore();
  } catch (err) {
    showLoadError(stage, err);
    return;
  }

  const status = $("status");
  const notice = $("notice");
  const stagesEl = $("stages");
  const chartEl = $<HTMLTableElement>("chart");
  const chartScroll = $("chart-scroll");
  const listing = $("listing");
  const regsEl = $("regs");
  const memEl = $("mem");

  let chart: Chart = { rows: [], inStage: [], mismatch: false };
  const session = new Session(
    core,
    (t, prev) => addCycle(chart, t, prev),
    () => (chart = { rows: [], inStage: [], mismatch: false }),
  );
  const asm = (w: number) => session.asm(w);
  let rerender = () => {};
  const cycleTime = cycleTimeInput("pipelined", 200, () => rerender());
  $("programs").closest("label")!.after(cycleTime.el);

  function render(): void {
    const t = session.last;
    renderStatus(t);
    renderStages(t);
    renderChart();
    renderListing(listing, session);
    const panels = pipelinePanels(core, session);
    renderRegs(regsEl, core, panels);
    renderMem(memEl, panels);
  }

  function renderStatus(t: PipeTrace | null): void {
    notice.hidden = true;
    if (session.error) {
      notice.hidden = false;
      notice.textContent = `clock() threw: ${session.error}`;
    } else if (chart.mismatch) {
      notice.hidden = false;
      notice.textContent = "Diagram rows are off: clock() isn't setting trace.stall / trace.flush yet.";
    }

    if (!t) {
      status.replaceChildren(el("span", "", "Cycle —"), el("span", "muted", "  ·  Press Clock (S) to run the first cycle."));
      return;
    }
    const parts: (string | Node)[] = [el("span", "", `Cycle ${t.cycle}`)];
    if (!session.finished()) parts.push(el("span", "muted", `  ·  ${timeText(session.traces.length, cycleTime.ps())}`));
    const say = (text: string) => parts.push(el("span", "muted", "  ·  "), text);
    const hz = hazardText(session, t);
    if (hz) say(hz);
    if (session.finished()) {
      const ran = chart.rows.filter((r) => session.inProgram(r.pc) && r.flushedAt === null && [...r.cells.values()].includes(4));
      const lastWb = Math.max(0, ...ran.flatMap((r) => [...r.cells].filter(([, s]) => s === 4).map(([c]) => c)));
      const cycles = lastWb + 1;
      say(`Finished: ${ran.length} instructions, CPI ${(cycles / Math.max(1, ran.length)).toFixed(2)}, ${timeText(cycles, cycleTime.ps())}.`);
    }
    status.replaceChildren(...parts);
  }

  function renderStages(t: PipeTrace | null): void {
    stagesEl.replaceChildren(
      ...STAGES.map((name, s) => {
        const slot = t ? slotsOf(t)[s]! : null;
        const li = el("li", "st");
        li.append(el("span", "st-name", name));
        if (!slot || !slot.valid) {
          li.classList.add("bubble");
          li.append(el("span", "st-asm", t ? "bubble" : "—"));
        } else {
          li.append(el("span", "st-asm", asm(slot.word)), el("span", "st-pc", addr(slot.pc)));
          if (!session.inProgram(slot.pc)) li.classList.add("past-end");
        }
        if (t?.stall && (s === 0 || s === 1)) li.append(el("span", "badge b-stall", "held"));
        if (t?.stall && s === 2) li.append(el("span", "badge b-stall", "load"));
        if (t?.flush && (s === 0 || s === 1)) li.append(el("span", "badge b-flush", "flushed"));
        if (t?.flush && s === 2) li.append(el("span", "badge b-flush", "redirect"));
        return li;
      }),
    );
  }

  function renderChart(): void {
    const n = session.traces.length;
    const head = el("tr");
    head.append(el("th", "c-inst", "Instruction"));
    for (let c = 0; c < n; c++) head.append(el("th", c === n - 1 ? "now" : "", String(c)));
    const thead = el("thead");
    thead.append(head);

    const tbody = el("tbody");
    for (const row of chart.rows) {
      if (!session.inProgram(row.pc)) continue; // nops fetched past the end of the program
      const tr = el("tr");
      if (row.flushedAt !== null) tr.classList.add("flushed");
      const label = el("th", "c-inst");
      label.scope = "row";
      label.append(el("span", "c-pc", addr(row.pc)), " ", asm(row.word));
      tr.append(label);
      for (let c = 0; c < n; c++) {
        const s = row.cells.get(c);
        const td = el("td", c === n - 1 ? "now" : "");
        if (s !== undefined) {
          td.textContent = STAGES[s]!;
          td.classList.add(`s-${STAGES[s]!.toLowerCase()}`);
          if (row.cells.get(c - 1) === s) td.classList.add("stalled");
        } else if (row.flushedAt === c) {
          td.textContent = "×";
          td.classList.add("x");
        }
        tr.append(td);
      }
      tbody.append(tr);
    }
    chartEl.replaceChildren(thead, tbody);
    chartScroll.scrollLeft = chartScroll.scrollWidth;
  }

  rerender = wireControls($, session, render, RUN_MS).render;
  setupTour("chart", CHART_TOUR, $("toolbar"));
}

void main();
