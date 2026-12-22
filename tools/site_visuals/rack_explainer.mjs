// The Rack's "How it works" figure on /rack/ (Bible II.8, inbox fr2 Π31): the Rack drawn as a
// bench rack, built with the vendored anatomy kit (tools/site_visuals/anatomy/iso-kit.mjs).
// Writes assets/img/rack/how-it-works.svg (and assets/css/iso.css, the kit's styles), which tools/product_pages.py inlines beside the
// scroll steps; assets/js/explainer.js lights one group per step (data-part).
//
//   node tools/site_visuals/rack_explainer.mjs           write the SVG
//   node tools/site_visuals/rack_explainer.mjs --check   fail when the file is out of date
//
// Every count drawn here is the Rack's own: 8 slots (kSlots), lanes A-D, up to 5 bands,
// 8 macros (native/plugins/rack). The slots sit as in the site's old diagram: four on lane A,
// two on B, one on C and one on D.
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import * as k from "./anatomy/iso-kit.mjs";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const OUT = join(ROOT, "assets/img/rack/how-it-works.svg");

const WIDTH = 960;
const HEIGHT = 500;

const BASE = { x: -222, y: -86, w: 444, d: 178, r: 8 };
const BASE_H = 9;
const FOOT_H = 5;

const LANES = [["A", -56], ["B", -26], ["C", 4], ["D", 34]];
const RAIL_FROM = -128;
const RAIL_TO = 76;
const MOD = { w: 27, d: 20, h: 11 };
const SLOTS = [["A", 0], ["A", 1], ["A", 2], ["A", 3], ["B", 0], ["B", 1], ["C", 0], ["D", 0]];
const slotX = (i) => RAIL_FROM + 10 + i * (MOD.w + 22);
const laneY = (name) => LANES.find(([n]) => n === name)[1];

const INPUT = { x: -210, y: -70, w: 66, d: 120, r: 3 };
const INPUT_H = 16;
const MIX = { x: 88, y: -70, w: 40, d: 120, r: 3 };
const MIX_H = 14;
const OUTPUT = { x: 138, y: -70, w: 72, d: 120, r: 3 };
const OUTPUT_H = 18;
const MACRO = { x: -128, y: 60, w: 204, d: 18, r: 3 };
const MACRO_H = 6;
const KNOB_Z = MACRO_H;

const P = k.fitProjection(
  [...k.boxCorners(BASE, -BASE_H - FOOT_H, 0), [OUTPUT.x, OUTPUT.y, OUTPUT_H + 6], [slotX(1), laneY("A") - 14, 30]],
  WIDTH, HEIGHT, { pad: 22, azimuth: 64, elevation: 34 },
);

const at = (point) => k.iso(point, P);
const S = (paths, style) => k.solidSvg(paths, style);
const L = (d, style) => k.lineSvg(d, style);
const D = (points, style) => k.dotsSvg(points, style);
const depth = ([x, y]) => k.depthOf([x, y, 0], P);
const part = (name, body) => `<g data-part="${name}">${body}</g>`;

function knob(x, y, z, r, h, tone = "mid", lit = false) {
  return [
    S(k.cylinder(x, y, r, z, h, P, 28, 0.4), { tone, lit }),
    L(k.knurl(x, y, r, z + 0.6, z + h - 0.4, Math.round(r * 6), P), { tone: "lo" }),
    L(k.lineOnTop([x, y], [x + r * 0.7, y - r * 0.7], z + h, P), { tone: "hi" }),
    D([at([x, y, z + h])], { size: 0.45, tone: "hi" }),
  ].join("");
}

function jack(x, y, z) {
  return [
    S(k.cylinder(x, y, 5, z, 2, P, 24, 0.3), { tone: "mid" }),
    S(k.cylinder(x, y, 3.4, z + 2, 3, P, 24), { tone: "mid" }),
    L(k.ring(x, y, 1.6, z + 5, P, 16), { tone: "hi" }),
  ].join("");
}

function base() {
  const out = [`<path class="iso-halo" d="${k.haloOf(BASE, -BASE_H - FOOT_H, BASE_H, P)}"/>`];
  for (const [x, y] of [...k.corners(BASE, 20)].sort((a, b) => depth(a) - depth(b))) {
    out.push(S(k.cylinder(x, y, 7, -BASE_H - FOOT_H, 1.6, P, 28), { tone: "lo" }));
    out.push(S(k.cylinder(x, y, 5.4, -BASE_H - FOOT_H + 1.6, FOOT_H - 1.6, P, 28), { tone: "mid" }));
  }
  out.push(S(k.slabOf(BASE, -BASE_H, BASE_H, P, 8, 1.6), { tone: "mid" }));
  out.push(L(k.planOutline(k.insetPlan(BASE, 5), 0, P), { tone: "lo" }));
  const screws = k.corners(BASE, 10);
  out.push(L(screws.map(([x, y]) => k.ring(x, y, 2.2, 0, P, 16)).join(""), { tone: "lo" }));
  out.push(D(screws.map(([x, y]) => at([x, y, 0])), { size: 0.5 }));
  // ruler strip along the front edge
  const strip = { x: -200, y: BASE.y + BASE.d - 12, w: 400, d: 6, r: 1 };
  out.push(S(k.slabOf(strip, 0, 0.6, P, 3), { tone: "lo", crease: "none" }));
  const ticks = k.topTicks(strip.x + 4, strip.x + strip.w - 4, 4, 5, strip.y + 0.6, 0.6, [1.8, 3.4], P);
  out.push(L(ticks.minor, { tone: "lo" }), L(ticks.major, { tone: "mid" }));
  out.push(D([at([strip.x + 2, strip.y + 3, 0.6]), at([strip.x + strip.w - 2, strip.y + 3, 0.6])], { size: 0.45 }));
  // label plate at the back right
  const plate = { x: 150, y: BASE.y + 4, w: 54, d: 10, r: 1 };
  out.push(S(k.slabOf(plate, 0, 0.6, P, 3), { tone: "lo", crease: "none" }));
  out.push(k.faceTextSvg(k.topMatrix([plate.x + 4, plate.y + 6.5], 0.6, P, "x"), "NULL RACK", { size: 4, tone: "mid" }));
  out.push(D([at([plate.x + 2, plate.y + 5, 0.6]), at([plate.x + plate.w - 2, plate.y + 5, 0.6])], { size: 0.4 }));
  return out.join("");
}

function input() {
  const out = [S(k.slabOf(INPUT, 0, INPUT_H, P, 6, 0.8), { tone: "mid" })];
  out.push(L(k.planOutline(k.insetPlan(INPUT, 3), INPUT_H, P), { tone: "faint" }));
  out.push(D(k.corners(INPUT, 3.5).map(([x, y]) => at([x, y, INPUT_H])), { size: 0.45 }));
  out.push(jack(INPUT.x + 16, INPUT.y + 18, INPUT_H));
  out.push(knob(INPUT.x + 44, INPUT.y + 18, INPUT_H, 7, 6));
  out.push(k.faceTextSvg(k.topMatrix([INPUT.x + 8, INPUT.y + 34], INPUT_H, P, "x"), "IN", { size: 4, tone: "mid" }));
  return out.join("");
}

function bands() {
  // the band splitter on the input block: five band lamps and the two crossover knobs
  const out = [];
  const strip = { x: INPUT.x + 8, y: INPUT.y + 46, w: 18, d: 64, r: 2 };
  out.push(S(k.slabOf(strip, INPUT_H, 1.2, P, 3, 0.3), { tone: "lo", crease: "none" }));
  for (let i = 0; i < 5; i++) {
    const y = strip.y + 8 + i * 12;
    out.push(S(k.cylinder(strip.x + 9, y, 3, INPUT_H + 1.2, 1.6, P, 20), { tone: "hi", lit: true }));
  }
  out.push(knob(INPUT.x + 46, INPUT.y + 62, INPUT_H, 6, 5));
  out.push(knob(INPUT.x + 46, INPUT.y + 92, INPUT_H, 6, 5));
  return out.join("");
}

function rails() {
  const out = [];
  for (const [name, y] of LANES) {
    out.push(S(k.slabOf({ x: RAIL_FROM, y: y - 3, w: RAIL_TO - RAIL_FROM, d: 6, r: 1 }, 0, 2.4, P, 3, 0.4), { tone: "mid" }));
    for (const x of [RAIL_FROM - 4, RAIL_TO]) out.push(S(k.slabOf({ x, y: y - 5, w: 4, d: 10, r: 1 }, 0, 5, P, 3, 0.4), { tone: "mid" }));
    out.push(D([RAIL_FROM + 4, RAIL_TO - 4].map((x) => at([x, y, 2.4])), { size: 0.4 }));
    out.push(k.faceTextSvg(k.topMatrix([RAIL_FROM - 13, y + 2], 0, P, "x"), name, { size: 6, tone: "hi" }));
  }
  // the signal runs from the input to every lane, and from every lane to the lane mix
  const lines = [];
  for (const [, y] of LANES) {
    lines.push(k.lineOnTop([INPUT.x + INPUT.w, y], [RAIL_FROM - 4, y], 0.2, P));
    lines.push(k.lineOnTop([RAIL_TO + 4, y], [MIX.x, y], 0.2, P));
  }
  out.push(L(lines.join(""), { tone: "mid" }));
  out.push(D(LANES.flatMap(([, y]) => [[INPUT.x + INPUT.w, y], [RAIL_FROM - 4, y], [RAIL_TO + 4, y], [MIX.x, y]]).map(([x, y]) => at([x, y, 0.2])), { size: 0.6, tone: "mid" }));
  return out.join("");
}

function module(x, y, n) {
  const plan = { x, y: y - MOD.d / 2, w: MOD.w, d: MOD.d, r: 2 };
  const out = [`<path class="iso-halo" d="${k.haloOf(k.insetPlan(plan, 2), 2.4, 0.1, P)}" style="filter:blur(3px)"/>`];
  out.push(S(k.slabOf(plan, 2.4, MOD.h, P, 4, 0.6), { tone: "hi", lit: true }));
  const top = 2.4 + MOD.h;
  out.push(k.faceTextSvg(k.topMatrix([plan.x + 3, plan.y + 4.6], top, P, "x"), String(n), { size: 3.4, tone: "mid" }));
  out.push(knob(x + 8, y + 3, top, 3.4, 3, "mid"));
  out.push(knob(x + 19, y + 3, top, 3.4, 3, "mid"));
  out.push(D([at([plan.x + 2, plan.y + plan.d - 2, top]), at([plan.x + plan.w - 2, plan.y + plan.d - 2, top])], { size: 0.4, tone: "lo" }));
  return out.join("");
}

function slots() {
  const items = SLOTS.map(([lane, i], n) => ({ x: slotX(i), y: laneY(lane), n: n + 1 }));
  items.sort((a, b) => depth([a.x, a.y]) - depth([b.x, b.y]));
  return items.map(({ x, y, n }) => module(x, y, n)).join("");
}

function mix() {
  const out = [S(k.slabOf(MIX, 0, MIX_H, P, 6, 0.8), { tone: "mid" })];
  out.push(D(k.corners(MIX, 3.5).map(([x, y]) => at([x, y, MIX_H])), { size: 0.45 }));
  for (const [, y] of LANES) {
    out.push(L(k.lineOnTop([MIX.x + 8, y], [MIX.x + MIX.w - 8, y], MIX_H, P), { tone: "lo" }));
    out.push(D([at([MIX.x + 8, y, MIX_H]), at([MIX.x + MIX.w - 8, y, MIX_H])], { size: 0.5, tone: "mid" }));
    const cap = { x: MIX.x + 14, y: y - 4, w: 6, d: 8, r: 1 };
    out.push(S(k.slabOf(cap, MIX_H, 4, P, 3, 0.4), { tone: "hi", lit: true }));
  }
  out.push(k.faceTextSvg(k.topMatrix([MIX.x + 5, MIX.y + MIX.d - 5], MIX_H, P, "x"), "MIX", { size: 4, tone: "mid" }));
  return out.join("");
}

function output() {
  const out = [S(k.slabOf(OUTPUT, 0, OUTPUT_H, P, 6, 0.8), { tone: "mid" })];
  out.push(L(k.planOutline(k.insetPlan(OUTPUT, 3), OUTPUT_H, P), { tone: "faint" }));
  out.push(D(k.corners(OUTPUT, 3.5).map(([x, y]) => at([x, y, OUTPUT_H])), { size: 0.45 }));
  const [cx, cy, r] = [OUTPUT.x + 36, OUTPUT.y + 34, 22];
  const top = OUTPUT_H + 5;
  out.push(S(k.cylinder(cx, cy, r, OUTPUT_H, 5, P, 64, 0.8), { tone: "hi", lit: true }));
  out.push(L(k.ring(cx, cy, r - 2.4, top, P, 64), { tone: "lo" }));
  const ticks = k.radialTicks(cx, cy, r - 2.4, 40, 5, top, [1.4, 3], P, -Math.PI * 0.75, Math.PI * 1.5);
  out.push(L(ticks.minor, { tone: "lo" }), L(ticks.major, { tone: "mid" }));
  const a = Math.PI * 0.18;
  out.push(`<path class="iso-line" data-tone="lit" data-part-needle d="${k.lineOnTop([cx, cy], [cx + Math.sin(a) * (r - 5), cy - Math.cos(a) * (r - 5)], top + 0.2, P)}" style="stroke-width:1.1"/>`);
  out.push(D([at([cx, cy, top + 0.2])], { size: 0.7, tone: "hi" }));
  out.push(k.faceTextSvg(k.topMatrix([cx, cy + 10], top, P, "x"), "LUFS", { size: 3, tone: "lo", anchor: "middle" }));
  out.push(knob(OUTPUT.x + 16, OUTPUT.y + 82, OUTPUT_H, 7, 6));
  out.push(knob(OUTPUT.x + 40, OUTPUT.y + 82, OUTPUT_H, 7, 6));
  out.push(jack(OUTPUT.x + 60, OUTPUT.y + 104, OUTPUT_H));
  out.push(k.faceTextSvg(k.topMatrix([OUTPUT.x + 44, OUTPUT.y + 112], OUTPUT_H, P, "x"), "OUT", { size: 4, tone: "mid" }));
  return out.join("");
}

function macros() {
  const out = [S(k.slabOf(MACRO, 0, MACRO_H, P, 4, 0.6), { tone: "mid" })];
  out.push(D([at([MACRO.x + 3, MACRO.y + 9, MACRO_H]), at([MACRO.x + MACRO.w - 3, MACRO.y + 9, MACRO_H])], { size: 0.45 }));
  for (let i = 0; i < 8; i++) out.push(knob(MACRO.x + 14 + i * 25, MACRO.y + 9, KNOB_Z, 6, 5, i === 0 ? "hi" : "mid", i === 0));
  // macro 1 moves three slots at once: patch cables from its knob to slots 2, 4 and 6
  const from = at([MACRO.x + 14, MACRO.y + 9, KNOB_Z + 5]);
  for (const n of [2, 4, 6]) {
    const [lane, i] = SLOTS[n - 1];
    const x = slotX(i) + MOD.w / 2, y = laneY(lane);
    const to = at([x, y + MOD.d / 2 - 3, 2.4 + MOD.h]);
    const mid = at([(MACRO.x + 14 + x) / 2, (MACRO.y + 9 + y) / 2, 34]);
    out.push(k.wireSvg(from, to, { via: [mid], tone: "hi", ends: "to", size: 1.1 }));
  }
  out.push(D([from], { size: 1.1, tone: "hi" }));
  return out.join("");
}

function feedback() {
  // the feedback loop: from slot 4 back into slot 1, over the top of lane A
  const top = 2.4 + MOD.h;
  const a = at([slotX(3) + MOD.w / 2, laneY("A") - MOD.d / 2 + 3, top]);
  const b = at([slotX(0) + MOD.w / 2, laneY("A") - MOD.d / 2 + 3, top]);
  const y = laneY("A") - MOD.d / 2 + 3, x0 = slotX(0) + MOD.w / 2, x1 = slotX(3) + MOD.w / 2;
  const via = [0.15, 0.35, 0.5, 0.65, 0.85].map((f) => at([x1 + (x0 - x1) * f, y - 4, top + 26 * Math.sin(Math.PI * f)]));
  return k.wireSvg(a, b, { via, tone: "mid", dashed: true, size: 1.1 });
}

const svg = k.figureSvg({
  width: WIDTH,
  height: HEIGHT,
  className: "rx-svg",
  label:
    "The NULL JSFX Rack drawn as a bench rack. The input block on the left holds the input jack, the gain and the band splitter with five band lamps. Four rails, lanes A to D, carry eight module slots: four on lane A, two on B, one on C and one on D. A lane mix with four faders and the output block with a loudness dial sit on the right. Along the front, eight macro knobs; macro 1 is patched to slots 2, 4 and 6, and a dashed cable feeds slot 4 back into slot 1.",
  body: [
    base(),
    part("lanes", rails()),
    part("input", input()),
    part("bands", bands()),
    part("macros", macros().split("<g class=\"iso-wire\"")[0]),
    part("slots", slots()),
    part("lanes", mix()),
    part("feedback", feedback()),
    part("macros", macros().slice(macros().split("<g class=\"iso-wire\"")[0].length)),
    part("output", output()),
  ],
});

// The kit's stylesheet for the figure, without its card and legend rules, following the site's
// theme (the site sets data-theme on <html>, the kit on its wrapper) and the site's dark page.
const css = "/* generated by tools/site_visuals/rack_explainer.mjs from the anatomy kit's ISO_CSS (MIT); do not edit */\n" +
  k.ISO_CSS.split("\n")
    .filter((line) => !/^\.iso-(figure|plate|legend|keys|key|swatch)|^@media \(max-width/.test(line))
    .join("\n")
    .replace('.iso[data-theme="light"]{', '[data-theme="light"] .iso{')
    .replace("--anatomy-paper:#131313;", "--anatomy-paper:#1b1a18;")
    .replace("--anatomy-paper:#fbfbfa;", "--anatomy-paper:#ffffff;") + "\n";

const files = [[OUT, svg + "\n"], [join(ROOT, "assets/css/iso.css"), css]];
if (process.argv.includes("--check")) {
  for (const [path, text] of files) {
    let old = "";
    try { old = readFileSync(path, "utf8"); } catch { /* missing */ }
    if (old !== text) {
      console.error(`rack_explainer: ${path.slice(ROOT.length + 1)} is out of date; run node tools/site_visuals/rack_explainer.mjs`);
      process.exit(1);
    }
  }
  console.log("rack_explainer: up to date");
} else {
  for (const [path, text] of files) writeFileSync(path, text);
  console.log("rack_explainer: wrote assets/img/rack/how-it-works.svg and assets/css/iso.css");
}
