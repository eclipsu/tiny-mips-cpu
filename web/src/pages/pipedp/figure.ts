// The pipelined datapath (Lecture 21 style): IF | ID | EX | MEM | WB separated by the four
// pipeline registers. Every stage is drawn for the instruction it holds this cycle, so up to
// five instructions light the figure at once. Which instruction is where, and every value on a
// wire, comes from the CycleTrace that PipelineCpu::clock() returns (see wasm/bindings.cpp).

import type { Control, DecodedWord, PipeTrace } from "../../shared/core";

/** The instruction one stage holds, decoded. */
export interface StageView {
  pc: number;
  word: number;
  d: DecodedWord;
  c: Control;
  /** false for the nops fetched past the end of the program. */
  inProgram: boolean;
}

export interface FigView {
  /**
   * pipelined: five instructions, one per stage, with pipeline registers and hazard hardware.
   * single: one instruction uses every stage in one long cycle; no pipeline registers.
   */
  mode: "pipelined" | "single";
  /** Values on the wires. The single-cycle page builds this from Cpu::step()'s StepTrace. */
  t: PipeTrace;
  /** IF, ID, EX, MEM, WB; null where the stage holds a bubble (or, single-cycle, isn't reached yet). */
  st: (StageView | null)[];
  /** The PC takes the branch / jump target this cycle. */
  redirect: boolean;
  /** HI and LO now, and whether this cycle wrote them. */
  hi: number;
  lo: number;
  hiloWritten: boolean;
  asm: (word: number) => string;
  regName: (r: number) => string;
}

const STAGE_NAMES = ["IF", "ID", "EX", "MEM", "WB"] as const;
const SHIFTS = new Set(["sll", "srl", "sra"]);
const ZERO_EXT = new Set(["andi", "ori", "lui"]);

const dec = (v: number) => String(v | 0);
const addr = (v: number) => "0x" + (v >>> 0).toString(16).toUpperCase();
const hex8 = (v: number) => "0x" + (v >>> 0).toString(16).toUpperCase().padStart(8, "0");

// ---------- What each instruction uses ----------

const known = (s: StageView | null): s is StageView => !!s && s.d.format !== "Unknown";
const usesAlu = (s: StageView | null) => known(s) && !s.c.jump && !s.c.hilo_write && !s.c.from_hi && !s.c.from_lo;
const usesImm = (s: StageView | null) => known(s) && (s.c.alu_src || SHIFTS.has(s.d.mnemonic));
const usesRegA = (s: StageView | null) => usesAlu(s) && s!.d.mnemonic !== "lui";
const changesPc = (s: StageView | null) => known(s) && (s.c.branch || s.c.jump);
const usesMem = (s: StageView | null) => known(s) && (s.c.mem_read || s.c.mem_write);
const writesAlu = (s: StageView | null) => known(s) && s.c.reg_write && !s.c.mem_to_reg;

// ---------- SVG helpers ----------

const SVG_NS = "http://www.w3.org/2000/svg";
function s<K extends keyof SVGElementTagNameMap>(
  tag: K,
  attrs: Record<string, string | number> = {},
  ...children: (Node | string)[]
): SVGElementTagNameMap[K] {
  const node = document.createElementNS(SVG_NS, tag);
  for (const [k, val] of Object.entries(attrs)) node.setAttribute(k, String(val));
  node.append(...children);
  return node;
}

type Pt = readonly [number, number];
const pathOf = (pts: readonly Pt[]) => pts.map(([x, y], i) => `${i ? "L" : "M"} ${x} ${y}`).join(" ");

const HEAD = 11;
function withHead(pts: readonly Pt[]): { line: string; head: string } {
  const tip = pts[pts.length - 1]!;
  const from = pts[pts.length - 2]!;
  const dx = Math.sign(tip[0] - from[0]);
  const dy = Math.sign(tip[1] - from[1]);
  const base: Pt = [tip[0] - dx * HEAD, tip[1] - dy * HEAD];
  const w = 6;
  const a: Pt = [base[0] + dy * w, base[1] - dx * w];
  const b: Pt = [base[0] - dy * w, base[1] + dx * w];
  return {
    line: pathOf([...pts.slice(0, -1), base]),
    head: `M ${a[0]} ${a[1]} L ${tip[0]} ${tip[1]} L ${b[0]} ${b[1]} Z`,
  };
}

function text(x: number, y: number, str: string, cls: string, anchor = "middle"): SVGTextElement {
  return s("text", { x, y, class: cls, "text-anchor": anchor }, str);
}

// ---------- Layout ----------

export const VIEW_W = 1480;
export const VIEW_H = 840;
/** The circuit sits below the stage headers. */
const TOP = 44;

/** Pipeline registers: x of each bar (24 wide). */
const BARS = [
  { x: 300, name: "IF/ID" },
  { x: 690, name: "ID/EX" },
  { x: 1040, name: "EX/MEM" },
  { x: 1290, name: "MEM/WB" },
] as const;
const BAR_W = 24;
const BAR_TOP = 110;
const BAR_BOT = 720;

/** Horizontal extent of each stage. */
const REGIONS: [number, number][] = [
  [0, 300],
  [324, 690],
  [714, 1040],
  [1064, 1290],
  [1314, VIEW_W],
];

// ---------- Buses ----------

interface Bus {
  id: string;
  name: string;
  /** The stage whose instruction drives it (-1: hazard hardware). */
  stage: number;
  pts: readonly Pt[];
  on: (v: FigView) => boolean;
  kind?: "data" | "ctl" | "alert" | "fwd";
  dots?: readonly Pt[];
  label?: { at: Pt; anchor?: "start" | "middle" | "end" };
  tag?: { at: Pt; value: (v: FigView) => string | null };
}

const ID = (v: FigView) => v.st[1] ?? null;
const EX = (v: FigView) => v.st[2] ?? null;
const MEM = (v: FigView) => v.st[3] ?? null;
const WB = (v: FigView) => v.st[4] ?? null;

const BUSES: Bus[] = [
  // ---- IF ----
  { id: "mux-pc", name: "Next PC", stage: 0, pts: [[52, 345], [70, 345]], on: () => true },
  { id: "pc-im", name: "PC → instruction memory", stage: 0, pts: [[140, 345], [165, 345]], on: () => true },
  { id: "pc-add", name: "PC → adder", stage: 0, pts: [[152, 345], [152, 180], [165, 180]], dots: [[152, 345]], on: () => true },
  {
    id: "add-ifid",
    name: "PC + 4",
    stage: 0,
    pts: [[245, 180], [300, 180]],
    on: () => true,
    tag: { at: [272, 200], value: (v) => addr(v.t.if_stage.pc + 4) },
  },
  {
    id: "pc4-loop",
    name: "PC + 4 (no branch)",
    stage: 0,
    pts: [[262, 180], [262, 122], [20, 122], [20, 320], [30, 320]],
    dots: [[262, 180]],
    on: (v) => !v.redirect && !v.t.stall,
    label: { at: [140, 114] },
  },
  { id: "im-ifid", name: "Instruction", stage: 0, pts: [[280, 345], [300, 345]], on: () => true },

  // ---- ID ----
  { id: "ifid-regs", name: "rs, rt", stage: 1, pts: [[324, 345], [400, 345]], on: (v) => known(ID(v)), label: { at: [362, 333] } },
  { id: "ifid-ctl", name: "opcode, funct", stage: 1, pts: [[364, 345], [364, 223], [470, 223]], dots: [[364, 345]], on: (v) => known(ID(v)) },
  { id: "ifid-imm", name: "Immediate field", stage: 1, pts: [[364, 345], [364, 580], [435, 580]], on: (v) => usesImm(ID(v)) || (known(ID(v)) && ID(v)!.c.branch) },
  { id: "ifid-pc4", name: "PC + 4", stage: 1, pts: [[324, 168], [690, 168]], on: (v) => changesPc(ID(v)), label: { at: [560, 160] } },
  { id: "regs-a", name: "Read data 1 (rs)", stage: 1, pts: [[630, 320], [690, 320]], on: (v) => known(ID(v)) },
  { id: "regs-b", name: "Read data 2 (rt)", stage: 1, pts: [[630, 400], [690, 400]], on: (v) => known(ID(v)) },
  {
    id: "ext-out",
    name: "Sign-extended immediate",
    stage: 1,
    pts: [[525, 580], [690, 580]],
    on: (v) => usesImm(ID(v)) || (known(ID(v)) && ID(v)!.c.branch),
    tag: {
      at: [612, 580],
      value: (v) => {
        const i = ID(v)!;
        return SHIFTS.has(i.d.mnemonic) ? String(i.d.shamt) : dec(ZERO_EXT.has(i.d.mnemonic) ? i.d.imm_zext : i.d.imm_sext);
      },
    },
  },
  { id: "ctl-idex", name: "Control signals", stage: 1, kind: "ctl", pts: [[620, 223], [690, 223]], on: (v) => known(ID(v)) },

  // ---- Hazard detection (load-use stall) ----
  {
    id: "hz-pc",
    name: "Hold PC and IF/ID",
    stage: -1,
    kind: "alert",
    pts: [[340, 135], [105, 135], [105, 300]],
    on: (v) => v.t.stall,
  },
  {
    id: "hz-bubble",
    name: "bubble",
    stage: -1,
    kind: "alert",
    pts: [[520, 135], [650, 135], [650, 214]],
    on: (v) => v.t.stall,
    label: { at: [600, 126] },
  },

  // ---- EX ----
  { id: "idex-pc4", name: "PC + 4, offset", stage: 2, pts: [[714, 180], [860, 180]], on: (v) => changesPc(EX(v)), label: { at: [787, 172] } },
  {
    id: "target",
    name: "Branch / jump target",
    stage: 2,
    kind: "alert",
    pts: [[950, 180], [1010, 180], [1010, 96], [10, 96], [10, 370], [30, 370]],
    on: (v) => v.redirect,
    label: { at: [460, 88] },
    tag: { at: [600, 96], value: (v) => addr(v.t.next_pc) },
  },
  {
    id: "md-in",
    name: "rs, rt → Mult / Div",
    stage: 2,
    pts: [[720, 400], [720, 570], [880, 570]],
    on: (v) => known(EX(v)) && EX(v)!.c.hilo_write,
    dots: [[720, 400]],
  },
  { id: "idex-a", name: "rs value", stage: 2, pts: [[714, 310], [760, 310]], on: (v) => usesRegA(EX(v)) || (known(EX(v)) && EX(v)!.c.hilo_write) },
  { id: "idex-b", name: "rt value", stage: 2, pts: [[714, 400], [760, 400]], on: (v) => known(EX(v)) && (!usesImm(EX(v)) || SHIFTS.has(EX(v)!.d.mnemonic) || EX(v)!.c.mem_write) },
  { id: "fwda-alu", name: "ALU input A", stage: 2, pts: [[782, 330], [890, 330]], on: (v) => usesRegA(EX(v)) },
  { id: "fwdb-src", name: "rt (forwarded)", stage: 2, pts: [[782, 420], [830, 420]], on: (v) => usesAlu(EX(v)) && !usesImm(EX(v)) },
  { id: "imm-src", name: "Immediate", stage: 2, pts: [[714, 580], [812, 580], [812, 460], [830, 460]], on: (v) => usesImm(EX(v)) },
  { id: "src-alu", name: "ALU input B", stage: 2, pts: [[852, 440], [890, 440]], on: (v) => usesAlu(EX(v)) },
  {
    id: "alu-out",
    name: "ALU result",
    stage: 2,
    pts: [[990, 385], [1040, 385]],
    on: (v) => known(EX(v)) && (EX(v)!.c.reg_write || usesMem(EX(v))),
    tag: { at: [1015, 362], value: (v) => (usesMem(EX(v)) ? addr(v.t.ex_result) : dec(v.t.ex_result)) },
  },
  { id: "sw-data", name: "Store data", stage: 2, pts: [[800, 420], [800, 520], [1040, 520]], dots: [[800, 420]], on: (v) => known(EX(v)) && EX(v)!.c.mem_write, label: { at: [920, 512] } },
  { id: "ctl-ex", name: "Control signals", stage: 2, kind: "ctl", pts: [[714, 223], [1040, 223]], on: (v) => known(EX(v)) },

  // Forwarding paths back into EX (drawn; lit once CycleTrace reports forwarding)
  { id: "fw-exmem", name: "Forward from EX/MEM", stage: 3, kind: "fwd", pts: [[1076, 385], [1076, 615], [745, 615], [745, 330], [760, 330]], dots: [[1076, 385], [745, 420]], on: () => false, label: { at: [800, 607] } },
  { id: "fw-exmem-b", name: "Forward from EX/MEM", stage: 3, kind: "fwd", pts: [[745, 420], [760, 420]], on: () => false },
  { id: "fw-memwb", name: "Forward from MEM/WB", stage: 4, kind: "fwd", pts: [[730, 760], [730, 350], [760, 350]], dots: [[730, 760], [730, 440]], on: () => false },
  { id: "fw-memwb-b", name: "Forward from MEM/WB", stage: 4, kind: "fwd", pts: [[730, 440], [760, 440]], on: () => false },

  // ---- MEM ----
  { id: "exmem-addr", name: "Address", stage: 3, pts: [[1064, 385], [1110, 385]], on: (v) => usesMem(MEM(v)) },
  { id: "exmem-wdata", name: "Write data", stage: 3, pts: [[1064, 520], [1090, 520], [1090, 470], [1110, 470]], on: (v) => known(MEM(v)) && MEM(v)!.c.mem_write },
  { id: "dm-out", name: "Read data", stage: 3, pts: [[1260, 400], [1290, 400]], on: (v) => known(MEM(v)) && MEM(v)!.c.mem_read },
  { id: "bypass", name: "ALU result (skips memory)", stage: 3, pts: [[1095, 385], [1095, 300], [1290, 300]], dots: [[1095, 385]], on: (v) => writesAlu(MEM(v)) },
  { id: "ctl-mem", name: "Control signals", stage: 3, kind: "ctl", pts: [[1064, 223], [1290, 223]], on: (v) => known(MEM(v)) },

  // ---- WB ----
  { id: "memwb-alu", name: "ALU result", stage: 4, pts: [[1314, 300], [1340, 300]], on: (v) => writesAlu(WB(v)) },
  { id: "memwb-mem", name: "Read data", stage: 4, pts: [[1314, 400], [1340, 400]], on: (v) => known(WB(v)) && WB(v)!.c.mem_to_reg },
  { id: "ctl-wb", name: "MemtoReg, RegWrite", stage: 4, kind: "ctl", pts: [[1314, 223], [1351, 223], [1351, 280]], on: (v) => known(WB(v)) },
  {
    id: "wb",
    name: "Write back",
    stage: 4,
    pts: [[1362, 350], [1400, 350], [1400, 760], [380, 760], [380, 455], [400, 455]],
    on: (v) => v.t.wb_write,
    label: { at: [1100, 780] },
    tag: { at: [900, 760], value: (v) => `${v.regName(v.t.wb_dest)} ← ${dec(v.t.wb_value)}` },
  },
];

// ---------- Drawing ----------

export interface Figure {
  svg: SVGSVGElement;
  update(v: FigView | null): void;
}

function busNode(b: Bus): SVGGElement {
  const g = s("g", { class: `bus${b.kind && b.kind !== "data" ? " " + b.kind : ""}`, "data-id": b.id });
  g.append(s("title", {}, b.name));
  const h = withHead(b.pts);
  g.append(s("path", { d: h.line, class: "b-line" }), s("path", { d: h.head, class: "b-head" }));
  for (const [x, y] of b.dots ?? []) g.append(s("circle", { cx: x, cy: y, r: 4.5, class: "b-dot" }));
  if (b.label) g.append(text(b.label.at[0], b.label.at[1], b.name, "b-label", b.label.anchor ?? "middle"));
  if (b.tag) {
    const t = s("g", { class: "tag", transform: `translate(${b.tag.at[0]} ${b.tag.at[1]})` });
    t.append(s("rect", { x: -20, y: -11, width: 40, height: 22, rx: 3, class: "tag-box" }), text(0, 1, "", "tag-text"));
    g.append(t);
  }
  return g;
}

export function createFigure(): Figure {
  const svg = s("svg", { viewBox: `0 0 ${VIEW_W} ${VIEW_H}`, class: "pipedp", role: "group" });

  // Stage backgrounds and headers
  const heads = s("g", { class: "stages" });
  REGIONS.forEach(([x0, x1], i) => {
    const cx = (x0 + x1) / 2;
    heads.append(
      s(
        "g",
        { class: "stage", "data-stage": i },
        s("rect", { x: x0 + 2, y: 8, width: x1 - x0 - 4, height: VIEW_H - 16, class: "stage-bg" }),
        text(cx, 30, STAGE_NAMES[i]!, "stage-name"),
        s("text", { x: cx, y: 58, class: "stage-asm", "text-anchor": "middle" }),
        s("text", { x: cx, y: 80, class: "stage-note", "text-anchor": "middle" }),
      ),
    );
  });
  svg.append(heads);

  const circuit = s("g", { transform: `translate(0 ${TOP})` });
  const buses = s("g", { class: "buses" });
  for (const b of BUSES) buses.append(busNode(b));
  circuit.append(buses);

  const units = s("g", { class: "units" });
  const unit = (id: string, ...kids: SVGElement[]) => {
    const g = s("g", { class: "unit", id }, ...kids);
    units.append(g);
    return g;
  };
  const mux = (id: string, x: number, y: number, h: number, ins: [number, string][]) =>
    unit(id, s("rect", { x, y, width: 22, height: h, rx: 11, class: "box k-mux" }), ...ins.map(([iy, n]) => text(x + 11, iy, n, "mux-in")));

  // IF
  mux("u-pcmux", 30, 300, 90, [[320, "0"], [370, "1"]]);
  unit(
    "u-pc",
    s("rect", { x: 70, y: 300, width: 70, height: 90, class: "box k-reg" }),
    text(105, 322, "PC", "u-title"),
    s("text", { x: 105, y: 362, class: "u-mid", "text-anchor": "middle", "data-v": "pc" }),
  );
  unit("u-add4", s("rect", { x: 165, y: 150, width: 80, height: 60, class: "box k-alu" }), text(205, 181, "+ 4", "u-title"));
  unit(
    "u-im",
    s("rect", { x: 165, y: 255, width: 115, height: 180, class: "box k-mem" }),
    text(222, 278, "Instruction", "u-title"),
    text(222, 297, "memory", "u-title"),
    s("text", { x: 222, y: 345, class: "u-small", "text-anchor": "middle", "data-v": "word" }),
  );

  // ID
  unit(
    "u-hazard",
    s("rect", { x: 340, y: 112, width: 180, height: 46, class: "box k-ctl" }),
    text(430, 136, "Hazard detection", "u-title-s"),
  );
  unit("u-ctl", s("rect", { x: 470, y: 196, width: 150, height: 54, class: "box k-ctl" }), text(545, 224, "Control", "u-title"));
  const regs = unit(
    "u-regs",
    s("rect", { x: 400, y: 280, width: 230, height: 200, class: "box k-reg" }),
    text(414, 302, "Registers", "u-title", "start"),
  );
  ([
    ["rs", 338, "read"],
    ["rt", 398, "read"],
    ["wr", 458, "write"],
  ] as const).forEach(([key, y, role]) => {
    regs.append(
      s(
        "g",
        { class: "reg-row", "data-row": key },
        text(414, y, role, "r-role", "start"),
        s("text", { x: 462, y, class: "r-name", "text-anchor": "start" }),
        s("text", { x: 620, y, class: "r-val", "text-anchor": "end" }),
      ),
    );
  });
  regs.append(s("line", { x1: 408, y1: 432, x2: 622, y2: 432, class: "r-rule" }));
  unit("u-ext", s("ellipse", { cx: 480, cy: 580, rx: 45, ry: 24, class: "box k-ctl" }), text(480, 581, "Extend", "u-title-s"));

  // EX
  unit("u-badd", s("rect", { x: 860, y: 150, width: 90, height: 60, class: "box k-alu" }), text(905, 174, "Add", "u-title"), text(905, 196, "target", "u-note"));
  mux("u-fwda", 760, 295, 70, [[310, "0"], [330, "1"], [350, "2"]]);
  mux("u-fwdb", 760, 385, 70, [[400, "0"], [420, "1"], [440, "2"]]);
  mux("u-alusrc", 830, 400, 80, [[420, "0"], [460, "1"]]);
  unit(
    "u-alu",
    s("path", { d: "M 890 280 L 990 330 L 990 440 L 890 490 L 890 400 L 910 385 L 890 370 Z", class: "box k-alu" }),
    text(945, 345, "ALU", "u-title"),
    s("text", { x: 945, y: 385, class: "u-mid", "text-anchor": "middle", "data-v": "alu-op" }),
  );
  unit(
    "u-fwd",
    s("rect", { x: 760, y: 640, width: 200, height: 46, class: "box k-ctl" }),
    text(860, 664, "Forwarding unit", "u-title-s"),
  );

  // Multiply / divide unit with HI and LO (mult, multu, div, divu write them; mfhi, mflo read them).
  // The whole box links to the Mult / Div page, with this instruction's operands when there is one.
  const mdLink = s("a", { href: "./muldiv.html", class: "md-link" });
  mdLink.append(
    s("title", {}, "Open the Mult / Div page: step this multiply or divide one iteration at a time"),
    s("rect", { x: 880, y: 532, width: 130, height: 70, class: "box k-alu" }),
    text(945, 548, "Mult / Div ↗", "u-title-s"),
    s("text", { x: 890, y: 570, class: "hl", "text-anchor": "start", "data-v": "hi" }),
    s("text", { x: 890, y: 590, class: "hl", "text-anchor": "start", "data-v": "lo" }),
  );
  unit("u-md", mdLink);

  // MEM
  unit(
    "u-dm",
    s("rect", { x: 1110, y: 330, width: 150, height: 180, class: "box k-mem" }),
    text(1185, 352, "Data memory", "u-title-s"),
    s("text", { x: 1185, y: 392, class: "u-small", "text-anchor": "middle", "data-v": "dm-op" }),
    s("text", { x: 1185, y: 428, class: "u-mid", "text-anchor": "middle", "data-v": "dm-addr" }),
    s("text", { x: 1185, y: 466, class: "u-mid", "text-anchor": "middle", "data-v": "dm-val" }),
  );

  // WB
  mux("u-wbmux", 1340, 280, 140, [[300, "0"], [400, "1"]]);

  circuit.append(units);

  // Pipeline registers, on top of the wires that cross them
  const bars = s("g", { class: "bars" });
  BARS.forEach((b) => {
    bars.append(s("line", { x1: b.x + BAR_W / 2, y1: BAR_TOP - 20, x2: b.x + BAR_W / 2, y2: BAR_BOT, class: "divider" }));
  });
  BARS.forEach((b, i) => {
    bars.append(
      s(
        "g",
        { class: "bar", "data-bar": i },
        s("rect", { x: b.x, y: BAR_TOP, width: BAR_W, height: BAR_BOT - BAR_TOP, class: "box k-reg" }),
        text(b.x + BAR_W / 2, BAR_TOP - 8, b.name, "bar-name"),
        s("text", { x: b.x + BAR_W / 2, y: BAR_BOT + 18, class: "bar-note", "text-anchor": "middle" }),
      ),
    );
  });
  circuit.append(bars);
  svg.append(circuit);

  // ---------- update ----------

  const busEls = new Map<string, SVGGElement>();
  svg.querySelectorAll<SVGGElement>("g.bus").forEach((g) => busEls.set(g.dataset.id!, g));
  const field = (key: string) => svg.querySelector<SVGTextElement>(`[data-v="${key}"]`)!;
  const idle = (id: string, on: boolean) => svg.querySelector(`#${id}`)!.classList.toggle("idle", !on);

  function setRow(key: "rs" | "rt" | "wr", show: boolean, name: string, val: string, cls: string): void {
    const row = svg.querySelector<SVGGElement>(`[data-row="${key}"]`)!;
    row.classList.toggle("off", !show);
    const nameEl = row.querySelector(".r-name")!;
    nameEl.textContent = show ? name : "—";
    nameEl.setAttribute("class", `r-name ${show ? cls : ""}`);
    row.querySelector(".r-val")!.textContent = show ? val : "";
  }

  function update(v: FigView | null): void {
    const single = v?.mode === "single";
    svg.classList.toggle("single", single);

    // Stage headers
    svg.querySelectorAll<SVGGElement>("g.stage").forEach((g, i) => {
      const sv = v ? v.st[i] ?? null : null;
      g.classList.toggle("past-end", !!sv && !sv.inProgram);
      const stalled = !!v && v.t.stall && (i === 0 || i === 1);
      const flushed = !!v && v.t.flush && (i === 0 || i === 1);
      g.classList.toggle("stalled", stalled);
      g.classList.toggle("flushed", flushed);
      g.classList.toggle("bubble", !!v && !sv && !single);
      g.classList.toggle("ahead", !!v && !sv && single);
      g.querySelector(".stage-asm")!.textContent = !v ? "" : sv ? (sv.d.format === "Unknown" ? "?" : sv.d.disassembly) : single ? "" : "bubble";
      let note = sv ? addr(sv.pc) : "";
      if (stalled) note = "stalled: waits a cycle";
      else if (flushed) note = "wrong path: flushed";
      else if (v && v.redirect && i === 2 && sv) note = single ? "next PC: target" : "branch/jump decided here";
      else if (v && v.t.stall && i === 2) note = "load: data not ready";
      g.querySelector(".stage-note")!.textContent = note;
    });

    for (const b of BUSES) {
      const g = busEls.get(b.id)!;
      const lit = !!v && b.on(v);
      g.classList.toggle("on", lit);
      if (b.tag) {
        const val = lit ? b.tag.value(v!) : null;
        const tg = g.querySelector<SVGGElement>(".tag")!;
        tg.style.display = val === null ? "none" : "";
        if (val !== null) {
          tg.querySelector("text")!.textContent = val;
          const w = Math.max(28, val.length * 9 + 14);
          const r = tg.querySelector("rect")!;
          r.setAttribute("x", String(-w / 2));
          r.setAttribute("width", String(w));
        }
      }
    }

    // Pipeline registers: note a hold (stall) or a squash (flush) on the bars they hit
    svg.querySelectorAll<SVGGElement>("g.bar").forEach((g, i) => {
      let note = "";
      if (v?.t.stall && i === 0) note = "hold";
      if (v?.t.stall && i === 1) note = "bubble";
      if (v?.t.flush && (i === 0 || i === 1)) note = "flush";
      g.classList.toggle("alert", note !== "");
      g.querySelector(".bar-note")!.textContent = note;
    });

    const id = v ? ID(v) : null;
    const ex = v ? EX(v) : null;
    const mem = v ? MEM(v) : null;
    const wb = v ? WB(v) : null;

    // IF
    idle("u-pcmux", !!v);
    idle("u-pc", !!v);
    idle("u-add4", !!v);
    idle("u-im", !!v);
    field("pc").textContent = v ? addr(v.t.if_stage.pc) : "";
    field("word").textContent = v ? hex8(v.t.if_stage.word) : "";

    // ID
    idle("u-hazard", !!v && v.t.stall);
    idle("u-ctl", known(id));
    idle("u-regs", known(id) || (!!v && v.t.wb_write));
    idle("u-ext", usesImm(id) || (known(id) && id.c.branch));
    const rn = v ? v.regName : () => "";
    setRow("rs", known(id), id ? rn(id.d.rs) : "", v ? dec(v.t.id_rs) : "", "f-rs");
    setRow("rt", known(id), id ? rn(id.d.rt) : "", v ? dec(v.t.id_rt) : "", "f-rt");
    setRow("wr", !!v && v.t.wb_write, v ? rn(v.t.wb_dest) : "", v ? dec(v.t.wb_value) : "", "f-rd");

    // EX
    idle("u-badd", changesPc(ex));
    idle("u-fwda", usesRegA(ex));
    idle("u-fwdb", known(ex) && !(usesImm(ex) && !SHIFTS.has(ex.d.mnemonic) && !ex.c.mem_write));
    idle("u-alusrc", usesAlu(ex));
    idle("u-alu", known(ex));
    idle("u-fwd", false);
    const mdUsed = known(ex) && (ex.c.hilo_write || ex.c.from_hi || ex.c.from_lo);
    idle("u-md", mdUsed || (!!v && v.hiloWritten));
    field("hi").textContent = v ? `HI ${hex8(v.hi)}` : "HI";
    field("lo").textContent = v ? `LO ${hex8(v.lo)}` : "LO";
    svg.querySelector('[data-v="hi"]')!.classList.toggle("hot", !!v && (v.hiloWritten || (known(ex) && ex.c.from_hi)));
    svg.querySelector('[data-v="lo"]')!.classList.toggle("hot", !!v && (v.hiloWritten || (known(ex) && ex.c.from_lo)));
    let mdHref = "./muldiv.html";
    if (v && known(ex) && ex.c.hilo_write) {
      const unsigned = ex.d.mnemonic.endsWith("u");
      const n = (x: number) => (unsigned ? String(x >>> 0) : String(x | 0));
      mdHref += "?" + new URLSearchParams({ op: ex.d.mnemonic, n: "32", a: n(v.t.id_rs), b: n(v.t.id_rt) });
    }
    mdLink.setAttribute("href", mdHref);
    let op = "";
    if (known(ex)) op = ex.c.hilo_write || ex.c.from_hi || ex.c.from_lo ? ex.d.mnemonic : ex.c.jump ? (ex.c.link ? "PC+4" : "") : ex.c.alu_op;
    field("alu-op").textContent = op;

    // MEM
    idle("u-dm", usesMem(mem));
    const memOn = usesMem(mem);
    field("dm-op").textContent = memOn ? (mem!.c.mem_write ? "write" : "read") : "";
    field("dm-addr").textContent = memOn ? `[${addr(v!.t.mem_addr)}]` : "";
    field("dm-val").textContent = memOn ? dec(mem!.c.mem_write ? v!.t.mem_wdata : v!.t.mem_rdata) : "";

    // WB
    idle("u-wbmux", known(wb) && wb.c.reg_write);

    svg.setAttribute("aria-label", v ? `Pipelined datapath, cycle ${v.t.cycle}` : "Pipelined datapath");
  }

  update(null);
  return { svg, update };
}
