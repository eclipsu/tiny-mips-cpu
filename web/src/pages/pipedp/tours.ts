// What the first-visit tour says on each datapath page.

import type { TourStep } from "../../shared/tour";

const COMMON_PANELS: TourStep[] = [
  {
    target: "#listing",
    title: "Instruction memory",
    body: "The program, one 32-bit word per line, loaded at address 0x0. The highlighted lines are the ones the CPU is working on. Open \"Edit program\" to paste your own words.",
  },
  {
    target: "#regs",
    title: "Registers",
    body: "The 32 registers, plus HI and LO. Blue: read this cycle. Yellow: written this cycle.",
  },
  {
    target: "#mem",
    title: "Memory",
    body: "Memory from 0x0: first the program, then data (the demos store at 0x100). The word fetched, and the word lw reads or sw writes, are marked.",
  },
];

export const PIPELINED_TOUR: TourStep[] = [
  {
    target: null,
    title: "A MIPS CPU in your browser",
    body: "The CPU is written in C++ and runs here as WebAssembly. This short tour shows what everything is. Press Escape to skip it.",
  },
  {
    target: "#programs",
    title: "Pick a program",
    body: "Each demo shows something different: forwarding, a load-use stall, branches that flush, calls and returns.",
  },
  {
    target: ".controls",
    title: "Clock it",
    body: "Clock runs one clock cycle. Back undoes one, Run keeps going, Reset starts over. Keys: S, B, R.",
  },
  {
    target: "#figure",
    title: "Five instructions at once",
    body: "Each column is a stage: IF, ID, EX, MEM, WB. The instruction in each stage is written on top. Black wires are in use this cycle. The tall bars are the pipeline registers between stages.",
  },
  {
    target: "#status",
    title: "What just happened",
    body: "The cycle number, the time so far, and why the pipeline stalled or flushed.",
  },
  {
    target: ".mode-toggle",
    title: "Pipelined or single-cycle",
    body: "Switch to the single-cycle CPU to compare: same program, same drawing, one instruction at a time.",
  },
  {
    target: ".cycle-time",
    title: "Cycle time",
    body: "How long one clock cycle takes. The status line turns cycles into time with it.",
  },
  ...COMMON_PANELS,
  {
    target: ".nav",
    title: "More pages",
    body: "Pipeline chart draws every instruction cycle by cycle. Mult / Div steps the multiplier and divider. Decoder takes any word apart.",
  },
  {
    target: ".tour-btn",
    title: "That's it",
    body: "Press Tour to see this again.",
  },
];

export const SINGLE_TOUR: TourStep[] = [
  {
    target: null,
    title: "The single-cycle CPU",
    body: "Every instruction goes through all five stages in one long clock cycle. Same drawing as the pipelined page, without the pipeline registers.",
  },
  {
    target: ".controls",
    title: "Step",
    body: "Step runs one instruction and draws it stage by stage. Back undoes one, Run keeps going. Keys: S, B, R.",
  },
  {
    target: "#figure",
    title: "One instruction, every stage",
    body: "The same instruction is on top of every column. Black wires are the ones it uses.",
  },
  {
    target: ".cycle-time",
    title: "A longer cycle",
    body: "The cycle has to fit the slowest instruction, so it is longer than the pipelined one. Compare the total time with the pipelined page.",
  },
  ...COMMON_PANELS,
  {
    target: ".tour-btn",
    title: "That's it",
    body: "Press Tour to see this again.",
  },
];

export const CHART_TOUR: TourStep[] = [
  {
    target: null,
    title: "The pipeline chart",
    body: "The same pipelined CPU, drawn as the classic table: one row per instruction, one column per cycle.",
  },
  {
    target: "#stages",
    title: "This cycle",
    body: "What each stage holds right now. A bubble is an empty slot.",
  },
  {
    target: "#chart",
    title: "Instructions × cycles",
    body: "Each row is one instruction as it moves IF → ID → EX → MEM → WB. Outlined cells are stalls; crossed-out rows were flushed.",
  },
  {
    target: ".controls",
    title: "Clock it",
    body: "Clock runs one cycle, Run keeps going. Keys: S, B, R.",
  },
  ...COMMON_PANELS,
  {
    target: ".tour-btn",
    title: "That's it",
    body: "Press Tour to see this again.",
  },
];
