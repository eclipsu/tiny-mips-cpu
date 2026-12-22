// A short guided tour: dims the page, outlines one element at a time and explains it.
// Each page has its own tour. It starts by itself the first time that page is opened (remembered
// in localStorage) and a "Tour" button in the title band plays it again.

import "../styles/tour.css";

export interface TourStep {
  /** CSS selector of the element to point at; null for a centred card. */
  target: string | null;
  title: string;
  body: string;
}

const KEY = (id: string) => `mips-tour-done:${id}`;

function seen(id: string): boolean {
  try {
    return localStorage.getItem(KEY(id)) === "1";
  } catch {
    return true; // storage blocked: never nag
  }
}

function markSeen(id: string): void {
  try {
    localStorage.setItem(KEY(id), "1");
  } catch {
    /* storage blocked */
  }
}

let active: (() => void) | null = null;

/** Play the tour now. */
export function startTour(id: string, steps: TourStep[]): void {
  active?.();
  const usable = steps.filter((s) => !s.target || visible(document.querySelector(s.target)));
  if (usable.length === 0) return;

  const opener = document.activeElement as HTMLElement | null;
  const shade = document.createElement("div");
  shade.className = "tour-shade";
  const ring = document.createElement("div");
  ring.className = "tour-ring";
  const card = document.createElement("div");
  card.className = "tour-card";
  card.setAttribute("role", "dialog");
  card.setAttribute("aria-modal", "true");
  card.setAttribute("aria-labelledby", "tour-title");
  card.innerHTML = `
    <p class="tour-count"></p>
    <h2 class="tour-title" id="tour-title"></h2>
    <p class="tour-body"></p>
    <div class="tour-buttons">
      <button type="button" class="tour-skip">Skip</button>
      <span class="tour-gap"></span>
      <button type="button" class="tour-back">Back</button>
      <button type="button" class="tour-next">Next</button>
    </div>`;
  document.body.append(shade, ring, card);

  const $ = <T extends HTMLElement>(sel: string) => card.querySelector(sel) as T;
  const back = $<HTMLButtonElement>(".tour-back");
  const next = $<HTMLButtonElement>(".tour-next");
  let at = 0;

  function place(): void {
    const step = usable[at]!;
    const target = step.target ? (document.querySelector(step.target) as HTMLElement | null) : null;
    const narrow = innerWidth < 640;
    card.classList.toggle("sheet", narrow);

    if (!target) {
      ring.style.display = "none";
      shade.classList.add("full");
      card.classList.add("center");
      card.style.left = card.style.top = "";
      return;
    }
    shade.classList.remove("full");
    card.classList.remove("center");
    ring.style.display = "";
    const r = target.getBoundingClientRect();
    const pad = 6;
    ring.style.left = `${r.left - pad}px`;
    ring.style.top = `${r.top - pad}px`;
    ring.style.width = `${r.width + pad * 2}px`;
    ring.style.height = `${r.height + pad * 2}px`;
    if (narrow) {
      card.style.left = card.style.top = "";
      return; // bottom sheet, placed by CSS
    }

    // Below the target if there is room, else above, else beside it; always on screen.
    const cw = card.offsetWidth;
    const ch = card.offsetHeight;
    const gap = 14;
    let top = r.bottom + gap;
    if (top + ch > innerHeight - 8) top = r.top - gap - ch;
    if (top < 8) top = Math.min(Math.max(8, r.top), innerHeight - ch - 8);
    let left = r.left;
    if (top >= r.top && top <= r.bottom) left = r.right + gap; // beside
    if (left + cw > innerWidth - 8) left = innerWidth - cw - 8;
    card.style.left = `${Math.max(8, left)}px`;
    card.style.top = `${Math.max(8, top)}px`;
  }

  function show(i: number): void {
    at = i;
    const step = usable[at]!;
    $(".tour-count").textContent = `${at + 1} of ${usable.length}`;
    $(".tour-title").textContent = step.title;
    $(".tour-body").textContent = step.body;
    back.disabled = at === 0;
    next.textContent = at === usable.length - 1 ? "Done" : "Next";
    const target = step.target ? document.querySelector(step.target) : null;
    if (target) target.scrollIntoView({ block: "nearest", inline: "nearest" });
    place();
    requestAnimationFrame(place); // after any scroll settles
    next.focus();
  }

  function close(): void {
    markSeen(id);
    shade.remove();
    ring.remove();
    card.remove();
    removeEventListener("resize", place);
    removeEventListener("scroll", place, true);
    document.removeEventListener("keydown", onKey, true);
    active = null;
    opener?.focus?.();
  }

  function onKey(e: KeyboardEvent): void {
    // While the tour is open, its keys win over the page's shortcuts.
    if (e.key === "Escape") close();
    else if (e.key === "ArrowRight") at < usable.length - 1 ? show(at + 1) : close();
    else if (e.key === "ArrowLeft" && at > 0) show(at - 1);
    else if (e.key === "Tab") {
      const buttons = [...card.querySelectorAll<HTMLButtonElement>("button:not(:disabled)")];
      const i = buttons.indexOf(document.activeElement as HTMLButtonElement);
      buttons[(i + (e.shiftKey ? -1 : 1) + buttons.length) % buttons.length]?.focus();
    } else if (e.key !== "Enter" && e.key !== " ") return;
    else return; // let Enter / Space press the focused button
    e.preventDefault();
    e.stopPropagation();
  }

  $<HTMLButtonElement>(".tour-skip").addEventListener("click", close);
  back.addEventListener("click", () => at > 0 && show(at - 1));
  next.addEventListener("click", () => (at < usable.length - 1 ? show(at + 1) : close()));
  shade.addEventListener("click", close);
  addEventListener("resize", place);
  addEventListener("scroll", place, true);
  document.addEventListener("keydown", onKey, true);
  active = close;
  show(0);
}

function visible(el: Element | null): boolean {
  if (!el) return false;
  const r = el.getBoundingClientRect();
  return r.width > 0 && r.height > 0;
}

/**
 * Adds a "Tour" button to the title band, and plays the tour once by itself the first time this
 * page is opened. Waits until the page is actually shown (a prerendered page is not).
 */
export function setupTour(id: string, steps: TourStep[], toolbar: HTMLElement): void {
  const btn = document.createElement("button");
  btn.type = "button";
  btn.className = "tour-btn";
  btn.textContent = "Tour";
  btn.title = "Show what everything on this page is";
  btn.addEventListener("click", () => startTour(id, steps));
  (toolbar.querySelector(".nav") ?? toolbar).append(btn);

  if (seen(id)) return;
  const go = () => setTimeout(() => startTour(id, steps), 400);
  const doc = document as Document & { prerendering?: boolean };
  if (doc.prerendering) document.addEventListener("prerenderingchange", go, { once: true });
  else go();
}
