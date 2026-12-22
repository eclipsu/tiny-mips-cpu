// Datapath page, pipelined (the default): clock a program through mips::PipelineCpu and watch up
// to five instructions move through the hardware at once. The single-cycle datapath is on
// single.html; the instructions × cycles chart is on chart.html.

import "../../styles/base.css";
import "../pipeline/pipeline.css";
import "./pipedp.css";

import { loadCore, type Core } from "../../shared/core";
import { modeToggle, navLinks, showLoadError } from "../../shared/frame";
import { el, hazardText, cycleTimeInput, pipelinePanels, renderListing, renderMem, renderRegs, timeText, Session, slotsOf, wireControls } from "../pipeline/session";
import { createFigure, type FigView } from "./figure";
import { setupTour } from "../../shared/tour";
import { PIPELINED_TOUR } from "./tours";

const RUN_MS = 1100;

async function main(): Promise<void> {
  const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;
  const stage = $("stage");
  const nav = navLinks("datapath");
  if (nav) $("toolbar").prepend(nav);
  $("toolbar").querySelector(".name")!.after(modeToggle("pipelined"));

  let core: Core;
  try {
    core = await loadCore();
  } catch (err) {
    showLoadError(stage, err);
    return;
  }

  const status = $("status");
  const notice = $("notice");
  const listing = $("listing");
  const regsEl = $("regs");
  const memEl = $("mem");
  const figure = createFigure();
  $("figure").append(figure.svg);

  const session = new Session(core);
  let rerender = () => {};
  const cycleTime = cycleTimeInput("pipelined", 200, () => rerender());
  $("programs").closest("label")!.after(cycleTime.el);

  function view(): FigView | null {
    const t = session.last;
    if (!t) return null;
    const regs = session.regs();
    return {
      mode: "pipelined",
      t,
      redirect: t.flush,
      hi: regs[32]!,
      lo: regs[33]!,
      hiloWritten: regs[32] !== session.regsBefore[32] || regs[33] !== session.regsBefore[33],
      st: slotsOf(t).map((slot) =>
        slot.valid
          ? { pc: slot.pc, word: slot.word, d: core.decode(slot.word), c: core.control(slot.word), inProgram: session.inProgram(slot.pc) }
          : null,
      ),
      asm: (w) => session.asm(w),
      regName: (r) => core.registerName(r),
    };
  }

  function render(): void {
    const t = session.last;
    figure.update(view());
    renderListing(listing, session);
    const panels = pipelinePanels(core, session);
    renderRegs(regsEl, core, panels);
    renderMem(memEl, panels);

    notice.hidden = true;
    if (session.error) {
      notice.hidden = false;
      notice.textContent = `clock() threw: ${session.error}`;
    } else if (session.flagsMissing) {
      notice.hidden = false;
      notice.textContent = "Stalls and flushes aren't shown: clock() isn't setting trace.stall / trace.flush yet.";
    }

    if (!t) {
      status.replaceChildren(el("span", "", "Cycle —"), el("span", "muted", "  ·  Press Clock (S) to run the first cycle."));
      return;
    }
    const parts: (string | Node)[] = [el("span", "", `Cycle ${t.cycle}`), el("span", "muted", `  ·  ${timeText(session.traces.length, cycleTime.ps())}`)];
    const hz = hazardText(session, t);
    if (hz) parts.push(el("span", "muted", "  ·  "), hz);
    else if (session.finished()) parts.push(el("span", "muted", "  ·  "), "Finished: every instruction has left the pipeline.");
    status.replaceChildren(...parts);
  }

  rerender = wireControls($, session, render, RUN_MS).render;
  setupTour("pipelined", PIPELINED_TOUR, $("toolbar"));
}

void main();
