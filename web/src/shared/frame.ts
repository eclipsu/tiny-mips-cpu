// Pieces shared by every page.

interface PageLink {
  id: string;
  label: string;
  href: string;
}

// Add new pages here and to vite.config.ts.
const PAGES: PageLink[] = [
  { id: "datapath", label: "Datapath", href: "./index.html" },
  { id: "chart", label: "Pipeline chart", href: "./chart.html" },
  { id: "muldiv", label: "Mult / Div", href: "./muldiv.html" },
  { id: "probe", label: "Decoder", href: "./decoder.html" },
];

/** Page links for the title band. Hidden while there is only one page. */
export function navLinks(current: string): HTMLElement | null {
  if (PAGES.length < 2) return null;
  const nav = document.createElement("nav");
  nav.className = "nav";
  nav.setAttribute("aria-label", "Pages");
  for (const page of PAGES) {
    const a = document.createElement("a");
    a.href = page.href;
    a.textContent = page.label;
    if (page.id === current) a.setAttribute("aria-current", "page");
    nav.append(a);
  }
  return nav;
}

/** Pipelined (index.html, the default) or single-cycle (single.html) view of the datapath. */
export type CpuMode = "pipelined" | "single";

/** Two-way switch between the pipelined and the single-cycle CPU, for the title band. */
export function modeToggle(current: CpuMode): HTMLElement {
  const group = document.createElement("div");
  group.className = "mode-toggle";
  group.setAttribute("role", "group");
  group.setAttribute("aria-label", "CPU");
  const modes: { id: CpuMode; label: string; href: string }[] = [
    { id: "pipelined", label: "Pipelined", href: "./index.html" },
    { id: "single", label: "Single-cycle", href: "./single.html" },
  ];
  for (const m of modes) {
    const a = document.createElement("a");
    a.href = m.href;
    a.textContent = m.label;
    if (m.id === current) a.setAttribute("aria-current", "page");
    group.append(a);
  }
  return group;
}

/** Shown if the WebAssembly module fails to load (usually: `npm run wasm` not run). */
export function showLoadError(where: HTMLElement, err: unknown): void {
  const box = document.createElement("div");
  box.className = "load-error";
  box.textContent =
    "Could not load the C++ core (WebAssembly).\n" + "Run `npm run wasm` in web/ and reload.\n\n" + String(err);
  where.replaceChildren(box);
}
