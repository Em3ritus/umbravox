#!/usr/bin/env node
// gen-grimoire.mjs: GRIMOIRE's fonts and pictures, drawn in code (all original shapes; the runes are invented, not a
// transcription of any real script). Writes docs/v2/examples/grimoire/{art,fonts}/ through the designer's own encoders,
// so the files are exactly what the designer would make. Deterministic: two runs give the same bytes.
//
//   node tools/gen-grimoire.mjs [--out DIR] [--sheet PNG]
//
// --out   the theme folder (default docs/v2/examples/grimoire); art/ and fonts/ are made under it
// --sheet also write a contact sheet PNG: a 480x320 mock screen at 1x and 2x, and every asset enlarged
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { imageToArt, artToBin, readArt } from '../web/designer/js/artfmt.js';
import { encodeFont, decodeFont } from '../web/designer/js/fontfmt.js';
import { encodePng } from './png.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

// The GRIMOIRE role colours (plan Task 9).
const hex = (s) => [parseInt(s.slice(1, 3), 16), parseInt(s.slice(3, 5), 16), parseInt(s.slice(5, 7), 16)];
export const C = {
  void: hex('#030203'), panel: hex('#0D0708'), grid: hex('#1A1012'), edge: hex('#3A2420'), edgeLit: hex('#6E3A2A'),
  dim: hex('#6A5E52'), bone: hex('#C9B897'), bright: hex('#EFE3C8'), witch: hex('#3C1A48'), witchHi: hex('#7A3E90'),
  blood: hex('#B8182A'), ember: hex('#E0412A'), liveHi: hex('#FF7A3A'), amber: hex('#B5720B'),
};

// ---------------------------------------------------------------------------------------------------------------
// A tiny RGBA canvas; alpha 0 is "not drawn".
class Pic {
  constructor(w, h) { this.w = w; this.h = h; this.d = new Uint8ClampedArray(w * h * 4); }
  set(x, y, c) {
    if (!c || x < 0 || y < 0 || x >= this.w || y >= this.h) return;
    this.d.set([c[0], c[1], c[2], 255], 4 * (y * this.w + x));
  }
  get(x, y) { const i = 4 * (y * this.w + x); return this.d[i + 3] ? [this.d[i], this.d[i + 1], this.d[i + 2]] : null; }
  fill(x, y, w, h, c) { for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) this.set(i, j, c); }
  // Mask rows ('#' etc.) through a key -> colour map; '.' and ' ' are skipped.
  mask(x, y, rows, key) { rows.forEach((r, j) => [...r].forEach((ch, i) => { if (key[ch]) this.set(x + i, y + j, key[ch]); })); }
}

// A small deterministic PRNG (mulberry32) for the embers.
function rng(seed) {
  let a = seed >>> 0;
  return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

// ---------------------------------------------------------------------------------------------------------------
// carved.fnt: 12 px carved capitals. Heavy 2 px stems, 1 px hairlines, flat wedge serifs, cut (not rounded) bowls.
// Nine rows of cap height on a 12 px line (one row above, two below).
const CARVED = {
  A: ['...#...', '..###..', '..#.##.', '.#..##.', '.#...##', '.######', '#....##', '#....##', '##..###'],
  B: ['######.', '.##..##', '.##..##', '.##.##.', '.####..', '.##..##', '.##..##', '.##..##', '######.'],
  C: ['..####.', '.##..##', '##....#', '##.....', '##.....', '##.....', '##....#', '.##..##', '..####.'],
  D: ['#####..', '.##.##.', '.##..##', '.##..##', '.##..##', '.##..##', '.##..##', '.##.##.', '#####..'],
  E: ['#######', '.##...#', '.##....', '.##..#.', '.#####.', '.##..#.', '.##....', '.##...#', '#######'],
  F: ['#######', '.##...#', '.##....', '.##..#.', '.#####.', '.##..#.', '.##....', '.##....', '####...'],
  G: ['..####.', '.##..##', '##....#', '##.....', '##..###', '##...##', '##...##', '.##..##', '..####.'],
  H: ['###..###', '.##..##.', '.##..##.', '.##..##.', '.######.', '.##..##.', '.##..##.', '.##..##.', '###..###'],
  I: ['####', '.##.', '.##.', '.##.', '.##.', '.##.', '.##.', '.##.', '####'],
  J: ['..####', '...##.', '...##.', '...##.', '...##.', '...##.', '#..##.', '##.##.', '.###..'],
  K: ['###.###', '.##..#.', '.##.#..', '.####..', '.###...', '.####..', '.##.##.', '.##..##', '###.###'],
  L: ['####...', '.##....', '.##....', '.##....', '.##....', '.##....', '.##...#', '.##..##', '#######'],
  M: ['##.....##', '.##...##.', '.###.###.', '.##.#.##.', '.##.#.##.', '.##.#.##.', '.##...##.', '.##...##.', '###...###'],
  N: ['##...###', '.##...#.', '.###..#.', '.#.##.#.', '.#.##.#.', '.#..###.', '.#...##.', '.#....#.', '###...#.'],
  O: ['..###..', '.##.##.', '##...##', '##...##', '##...##', '##...##', '##...##', '.##.##.', '..###..'],
  P: ['######.', '.##..##', '.##..##', '.##..##', '.#####.', '.##....', '.##....', '.##....', '####...'],
  Q: ['..###..', '.##.##.', '##...##', '##...##', '##...##', '##.#.##', '.##.##.', '..####.', '....###'],
  R: ['######..', '.##..##.', '.##..##.', '.##..##.', '.#####..', '.##.##..', '.##..##.', '.##..##.', '###..###'],
  S: ['.#####.', '##...##', '##....#', '.###...', '...###.', '.....##', '#....##', '##...##', '.#####.'],
  T: ['########', '#..##..#', '...##...', '...##...', '...##...', '...##...', '...##...', '...##...', '..####..'],
  U: ['###..###', '.##...#.', '.##...#.', '.##...#.', '.##...#.', '.##...#.', '.##...#.', '.##..#..', '..###...'],
  V: ['###..###', '.##...#.', '.##...#.', '..##.#..', '..##.#..', '..##.#..', '...###..', '...##...', '...#....'],
  W: ['###...###', '.##...##.', '.##...##.', '.##.#.##.', '.##.#.##.', '.##.#.##.', '.###.###.', '.##...##.', '.#.....#.'],
  X: ['###..###', '.##...#.', '..##.#..', '...##...', '...##...', '..#.##..', '.#...##.', '.#...##.', '###.####'],
  Y: ['###..###', '.##...#.', '..##.#..', '...##...', '...##...', '...##...', '...##...', '...##...', '..####..'],
  Z: ['#######', '#....##', '....##.', '...##..', '..##...', '.##....', '##.....', '##....#', '#######'],
  0: ['.####.', '##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '.####.'],
  1: ['..##..', '.###..', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..', '.####.'],
  2: ['.####.', '##..##', '....##', '...##.', '..##..', '.##...', '##....', '##...#', '######'],
  3: ['.####.', '##..##', '....##', '...##.', '..###.', '....##', '....##', '##..##', '.####.'],
  4: ['...##.', '..###.', '.#.##.', '#..##.', '#..##.', '######', '...##.', '...##.', '..####'],
  5: ['######', '##....', '##....', '#####.', '....##', '....##', '....##', '##..##', '.####.'],
  6: ['..###.', '.##...', '##....', '#####.', '##..##', '##..##', '##..##', '##..##', '.####.'],
  7: ['######', '#...##', '....##', '...##.', '...##.', '..##..', '..##..', '..##..', '.####.'],
  8: ['.####.', '##..##', '##..##', '.####.', '.####.', '##..##', '##..##', '##..##', '.####.'],
  9: ['.####.', '##..##', '##..##', '##..##', '.#####', '....##', '...##.', '..##..', '.###..'],
  '.': ['..', '..', '..', '..', '..', '..', '..', '##', '##'],
  '-': ['....', '....', '....', '....', '####', '....', '....', '....', '....'],
  ':': ['..', '..', '##', '##', '..', '..', '..', '##', '##'],
  '/': ['....#', '....#', '...#.', '...#.', '..#..', '.#...', '.#...', '#....', '#....'],
  '%': ['##....#', '##...#.', '....#..', '...#...', '..#....', '.#.....', '#...##.', '....##.', '.......'],
  '+': ['......', '......', '..##..', '..##..', '######', '..##..', '..##..', '......', '......'],
};
const CARVED_H = 12, CARVED_TOP = 1, CARVED_ASCENT = 10, CARVED_GAP = 1, CARVED_SPACE = 4;

// runes.fnt: 9 px, one invented rune per letter. Angular strokes on a 5x7 cell, one row above and one below.
const RUNES = {
  A: ['..#..', '.#.#.', '#.#.#', '..#..', '..#..', '..#..', '.###.'],
  B: ['#####', '..#..', '.#.#.', '#...#', '.#.#.', '..#..', '..#..'],
  C: ['#...#', '.#.#.', '..#..', '..#..', '..#..', '.#.#.', '#...#'],
  D: ['..#..', '..#..', '#####', '..#..', '#.#.#', '.###.', '..#..'],
  E: ['#.#.#', '#.#.#', '#####', '..#..', '..#..', '..#..', '#####'],
  F: ['#.#..', '.#...', '#.#..', '..#..', '..#.#', '...#.', '..#.#'],
  G: ['.###.', '#...#', '#.#.#', '..#..', '#.#.#', '#...#', '.###.'],
  H: ['#....', '##...', '#.#..', '#..#.', '#...#', '#....', '#....'],
  I: ['..#..', '.###.', '..#..', '..#..', '..#..', '.###.', '..#..'],
  J: ['....#', '...##', '..#.#', '.#..#', '#...#', '....#', '....#'],
  K: ['#.#.#', '.###.', '..#..', '..#..', '..#..', '.#.#.', '#...#'],
  L: ['#....', '#.#..', '#..#.', '#.#..', '#..#.', '#.#..', '#....'],
  M: ['#...#', '##.##', '#.#.#', '#...#', '#.#.#', '##.##', '#...#'],
  N: ['..#..', '.#.#.', '#...#', '.#.#.', '..#..', '..#..', '#####'],
  O: ['#####', '#...#', '#.#.#', '#...#', '#####', '..#..', '..#..'],
  P: ['..#..', '..#..', '#.#.#', '.#.#.', '#.#.#', '..#..', '..#..'],
  Q: ['#...#', '.#.#.', '..#..', '.#.#.', '#...#', '#...#', '#####'],
  R: ['.###.', '.#..#', '.#...', '.#.#.', '.##..', '.#...', '##...'],
  S: ['....#', '...#.', '..#..', '.###.', '..#..', '.#...', '#....'],
  T: ['#####', '#.#.#', '..#..', '..#..', '.###.', '#.#.#', '..#..'],
  U: ['#...#', '#...#', '#.#.#', '#.#.#', '.#.#.', '..#..', '..#..'],
  V: ['..#..', '.#.#.', '#.#.#', '.#.#.', '#.#.#', '.#.#.', '..#..'],
  W: ['###..', '..#..', '..###', '..#..', '###..', '..#..', '..###'],
  X: ['#....', '.#...', '..###', '..#..', '###..', '...#.', '....#'],
  Y: ['.#.#.', '.#.#.', '..#..', '#####', '..#..', '.#.#.', '#...#'],
  Z: ['#.#.#', '.#.#.', '#.#.#', '..#..', '..#..', '..#..', '.###.'],
  '.': ['.', '.', '.', '#', '.', '.', '.'],
};
const RUNES_H = 9, RUNES_TOP = 1, RUNES_ASCENT = 8, RUNES_GAP = 2, RUNES_SPACE = 4;

function glyph(code, rows, h, top, gap) {
  const w = Math.max(...rows.map((r) => r.length));
  const out = new Array(h).fill(0);
  rows.forEach((r, j) => { let v = 0; for (let x = 0; x < w; x++) v = v * 2 + (r[x] === '#' ? 1 : 0); out[top + j] = v; });
  return { code, adv: w + gap, w, rows: out };
}

function buildFont(table, h, top, ascent, gap, space) {
  const glyphs = [];
  for (let c = 32; c < 127; c++) {
    let ch = String.fromCharCode(c);
    if (!table[ch] && ch >= 'a' && ch <= 'z') ch = ch.toUpperCase();   // lower case is written in the capitals
    glyphs.push(table[ch] ? glyph(c, table[ch], h, top, gap) : { code: c, adv: space, w: 0, rows: new Array(h).fill(0) });
  }
  return { h, ascent, glyphs };
}

// ---------------------------------------------------------------------------------------------------------------
// frame.art (18x18, slice [6,6,6,6]): a bone rule and an ash rule, the bone rule crossing itself at each corner.
// Across a border, outside in: 0-1 open (the cross arms only), 2 bone, 3 panel, 4 ash, 5 panel; the middle is panel.
function drawFrame() {
  const S = 18, p = new Pic(S, S);
  p.fill(3, 3, S - 6, S - 6, C.panel);
  for (let i = 2; i < S - 2; i++) { p.set(i, 2, C.bone); p.set(i, S - 3, C.bone); p.set(2, i, C.bone); p.set(S - 3, i, C.bone); }
  for (let i = 4; i < S - 4; i++) { p.set(i, 4, C.edgeLit); p.set(i, S - 5, C.edgeLit); p.set(4, i, C.edgeLit); p.set(S - 5, i, C.edgeLit); }
  // the crossing: each rule runs two pixels past the corner, its tip in ash
  for (const [cx, cy, dx, dy] of [[2, 2, -1, -1], [S - 3, 2, 1, -1], [2, S - 3, -1, 1], [S - 3, S - 3, 1, 1]]) {
    p.set(cx + dx, cy, C.bone); p.set(cx + 2 * dx, cy, C.dim);
    p.set(cx, cy + dy, C.bone); p.set(cx, cy + 2 * dy, C.dim);
    p.set(cx - dx, cy - dy, C.ember);                                  // an ember seed inside the crossing
  }
  return [p];
}

// rule.art (240x6): a bone rule over an ash rule, inscription ticks every 6 px between them, diamond terminals.
function drawRule() {
  const W = 240, p = new Pic(W, 6);
  for (let x = 4; x < W - 4; x++) { p.set(x, 1, C.bone); p.set(x, 4, C.edgeLit); }
  for (let x = 9; x < W - 6; x += 6) {
    const k = (x / 6) | 0;
    p.set(x, 2, k % 4 === 0 ? C.ember : C.dim);
    if (k % 2 === 0) p.set(x, 3, C.edgeLit);
  }
  for (const cx of [2, W - 3]) p.mask(cx - 2, 0, ['..#..', '.#.#.', '#.#.#', '.#.#.', '..#..'], { '#': C.bone });
  for (const cx of [2, W - 3]) p.set(cx, 2, C.ember);
  return [p];
}

// sigil.art (28x28): a violet disc, a ring of small runes between two circles, an eye at the centre.
function drawSigil() {
  const S = 28, p = new Pic(S, S), c = (S - 1) / 2;
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) {
    const d = Math.hypot(x - c, y - c);
    if (d <= 13.6) p.set(x, y, d > 12.6 ? C.bone : d > 11.6 ? C.edge : d > 7.4 && d <= 8.4 ? C.witchHi : C.witch);
  }
  // eight 3x3 marks round the ring (radius 10), alternating two forms
  const marks = [['#.#', '.#.', '#.#'], ['.#.', '###', '.#.'], ['##.', '.#.', '.##'], ['#.#', '###', '...'],
    ['#.#', '.#.', '#.#'], ['.#.', '###', '.#.'], ['.##', '.#.', '##.'], ['...', '###', '#.#']];
  for (let k = 0; k < 8; k++) {
    const a = (k * Math.PI) / 4 - Math.PI / 2;
    const mx = Math.round(c + 10 * Math.cos(a)) - 1, my = Math.round(c + 10 * Math.sin(a)) - 1;
    p.mask(mx, my, marks[k], { '#': C.bone });
  }
  p.mask(Math.round(c) - 3, Math.round(c) - 3, ['...#...', '..###..', '.#...#.', '##.#.##', '.#...#.', '..###..', '...#...'],
    { '#': C.ember });
  p.set(Math.round(c), Math.round(c), C.liveHi);
  return [p];
}

// candle.art (16x40, 4 frames at 120 ms): a bone taper with wax runs on an iron dish, its flame leaning and breathing.
function drawCandle() {
  const flames = [
    // each frame: rows from the flame's tip down to the wick (rows 2..15); o outer ember, h hot, y amber, w bright core
    ['.......o........', '.......o........', '......oo........', '......oho.......', '......ohho......', '.....ohhho......',
      '.....ohyyho.....', '.....ohywho.....', '.....ohywho.....', '.....ohywho.....', '......hywh......', '......oyyo......', '.......oo.......'],
    ['........o.......', '........o.......', '.......oo.......', '.......oho......', '......ohho......', '......ohhho.....',
      '.....ohyyho.....', '.....ohywho.....', '.....ohywho.....', '.....ohywho.....', '......hywh......', '......oyyo......', '.......oo.......'],
    ['................', '.......o........', '.......o........', '......oho.......', '......ohho......', '.....ohhho......',
      '.....ohyyho.....', '.....ohywho.....', '.....ohwwho.....', '.....ohywho.....', '......hywh......', '......oyyo......', '.......oo.......'],
    ['................', '................', '........o.......', '.......oho......', '.......ohho.....', '......ohhho.....',
      '.....ohhyho.....', '.....ohywho.....', '.....ohywho.....', '.....ohywho.....', '......hywh......', '......oyyo......', '.......oo.......'],
  ];
  const fk = { o: C.ember, h: C.liveHi, y: C.amber, w: C.bright };
  const body = [
    // rows 15..39: wick, wax with runs (b bone, B bright, d dim shade, e ash), the dish (r edgeLit, g edge)
    '.......ee.......',
    '.....BbbbBd.....', '....BBbbbbbd....', '....Bbbbbbdd....', '....Bbbbbbdd....', '....Bbbbbbdd....', '....BbbbBbdd....',
    '....Bbbbbbdd....', '...BBbbbbbdd....', '...B.bbbbbdd....', '...b.Bbbbbdd....', '.....Bbbbbdd....', '.....Bbbbbddd...',
    '.....Bbbbbdd.d..', '.....Bbbbbdd.d..', '.....Bbbbbdd....', '.....Bbbbbdd....', '.....Bbbbbdd....', '....BBbbbbddd...',
    '..rrrrrrrrrrrr..', '.rgggggggggggggr', '..rrrrrrrrrrrr..', '.....rgggggr....', '.....rr..rrr....', '................'];
  const bk = { b: C.bone, B: C.bright, d: C.dim, e: C.edgeLit, r: C.edgeLit, g: C.edge };
  return flames.map((f) => { const p = new Pic(16, 40); p.mask(0, 2, f, fk); p.mask(0, 15, body, bk); return p; });
}

// embers.art (120x60, 6 frames at 100 ms): sparks that rise, sway and burn out over six frames, each on its own phase,
// so the loop has no seam (a spark that dies on frame 5 is born again on frame 0).
function drawEmbers() {
  const W = 120, H = 60, N = 6, r = rng(0x5EA1);
  const life = [C.blood, C.ember, C.liveHi, C.liveHi, C.ember, C.edgeLit];   // colour by age: kindle, flare, cool
  const sway = [0, 1, 1, 0, -1, -1];
  const sparks = [];
  for (let i = 0; i < 52; i++) {
    const low = r() ** 0.6;                                                    // more sparks low down, where they rise from
    sparks.push({ x: 3 + Math.floor(r() * (W - 6)), y: 20 + Math.floor(low * (H - 22)), ph: Math.floor(r() * N),
      rise: 2 + Math.floor(r() * 3), big: r() < 0.3, dir: r() < 0.5 ? 1 : -1 });
  }
  const frames = [];
  for (let f = 0; f < N; f++) {
    const p = new Pic(W, H);
    for (const s of sparks) {                                                  // trails first, so sparks sit on top
      const a = (f + s.ph) % N, x = s.x + s.dir * sway[a], y = s.y - s.rise * a;
      if (a >= 1 && a <= 4) { p.set(x - s.dir * (sway[a] - sway[a - 1]), y + 1, C.edge); p.set(x, y + 2, a <= 3 ? C.edge : null); }
    }
    for (const s of sparks) {
      const a = (f + s.ph) % N, x = s.x + s.dir * sway[a], y = s.y - s.rise * a;
      p.set(x, y, life[a]);
      if (s.big && a >= 1 && a <= 4) {
        p.set(x + s.dir, y, a === 4 ? C.blood : C.ember); p.set(x, y + 1, C.blood);
        if (a === 2 || a === 3) p.set(x, y, a === 2 ? C.bright : C.amber);
      }
    }
    frames.push(p);
  }
  return frames;
}

// ---------------------------------------------------------------------------------------------------------------
const ARTS = [
  ['frame', drawFrame, []], ['rule', drawRule, []], ['sigil', drawSigil, []],
  ['candle', drawCandle, [120, 120, 120, 120]], ['embers', drawEmbers, [100, 100, 100, 100, 100, 100]],
];

// Every generated file: { 'art/frame.art': Uint8Array, ... }.
export function generate() {
  const files = {};
  for (const [name, draw, delays] of ARTS) {
    const frames = draw(), { w, h } = frames[0];
    files[`art/${name}.art`] = artToBin(imageToArt(frames.map((f) => f.d), w, h, { w, h, delays, transparent: true }));
  }
  files['fonts/carved.fnt'] = encodeFont(buildFont(CARVED, CARVED_H, CARVED_TOP, CARVED_ASCENT, CARVED_GAP, CARVED_SPACE));
  files['fonts/runes.fnt'] = encodeFont(buildFont(RUNES, RUNES_H, RUNES_TOP, RUNES_ASCENT, RUNES_GAP, RUNES_SPACE));
  return files;
}

// ---------------------------------------------------------------------------------------------------------------
// The contact sheet: everything read back from the encoded files, so it shows what the device gets.
const rgb565 = (v) => [((v >> 11) & 31) * 255 / 31 | 0, ((v >> 5) & 63) * 255 / 63 | 0, (v & 31) * 255 / 31 | 0];
const artIndex = (a, f, x, y) => { const i = y * a.w + x, b = a.px[f][i >> 1]; return i & 1 ? b & 15 : b >> 4; };

function blitArt(dst, a, f, X, Y) {
  for (let y = 0; y < a.h; y++) for (let x = 0; x < a.w; x++) {
    const ix = artIndex(a, f, x, y);
    if (ix || !a.transparent) dst.set(X + x, Y + y, rgb565(a.pal[ix]));
  }
}
function nineArt(dst, a, X, Y, W, H, sl) {
  const src = (d, dn, sn, lo, hi) => (d < lo ? d : d >= dn - hi ? sn - (dn - d) : lo + (d - lo) % (sn - lo - hi));
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const ix = artIndex(a, 0, src(x, W, a.w, sl[0], sl[2]), src(y, H, a.h, sl[1], sl[3]));
    if (ix || !a.transparent) dst.set(X + x, Y + y, rgb565(a.pal[ix]));
  }
}
function textW(f, s) { let w = 0; for (const ch of s) w += f.glyphs[ch.charCodeAt(0) - 32].adv; return w; }
function text(dst, f, s, X, Y, col) {   // Y is the top of the line
  let x = X;
  for (const ch of s) {
    const g = f.glyphs[ch.charCodeAt(0) - 32];
    for (let y = 0; y < f.h; y++) for (let i = 0; i < g.w; i++) if ((g.rows[y] >> (g.w - 1 - i)) & 1) dst.set(x + i, Y + y, col);
    x += g.adv;
  }
}
function textC(dst, f, s, cx, Y, col) { text(dst, f, s, cx - (textW(f, s) >> 1), Y, col); }
function scaled(dst, src, X, Y, k) {
  for (let y = 0; y < src.h; y++) for (let x = 0; x < src.w; x++) { const c = src.get(x, y); if (c) dst.fill(X + x * k, Y + y * k, k, k, c); }
}

// A mock 480x320 screen in the theme's look (layout per the plan's Task 11), at 1x.
function mockScreen(A, F) {
  const s = new Pic(480, 320);
  s.fill(0, 0, 480, 320, C.void);
  // crown: title between two rule halves
  blitArt(s, A.rule, 0, 0, 14); blitArt(s, A.rule, 0, 240, 14);
  s.fill(240 - 46, 8, 92, 20, C.void);
  textC(s, F.carved, 'CODEX', 240, 10, C.bone);
  text(s, F.carved, '87%', 6, 2, C.dim); text(s, F.carved, 'SD', 456, 2, C.dim);
  // the page
  nineArt(s, A.frame, 40, 30, 400, 238, [6, 6, 6, 6]);
  blitArt(s, A.candle, 1, 44, 34); blitArt(s, A.candle, 2, 420, 34);
  const rows = [['2.4', 'NOCTURNE-AP', '-41', C.ember], ['5G', 'VESPERS_5G', '-58', C.witchHi], ['BLE', 'RELIQUARY', '-63', C.amber],
    ['2.4', 'ORDO-GUEST', '-70', C.ember], ['5G', 'CANDLEMASS', '-77', C.witchHi], ['2.4', 'SEXTON 0:14', '-81', C.ember],
    ['BLE', 'HOLLOW BELL', '-88', C.amber]];
  rows.forEach(([b, n, r, ink], i) => {
    const y = 80 + i * 22;
    text(s, F.carved, b, 70, y, ink); text(s, F.carved, n, 112, y, C.bone); text(s, F.carved, r, 380, y, C.dim);
    if (i < 6) for (let x = 70; x < 410; x += 3) s.set(x, y + 16, C.grid);
  });
  textC(s, F.runes, 'THE BOOK OF HEARD NAMES', 240, 54, C.edgeLit);
  for (let y = 80; y < 240; y += 6) s.set(424, y, C.dim);
  s.fill(423, 92, 3, 30, C.bone);
  // altar: five sigils on an arc, rune labels
  const lab = ['SCAN', 'CODEX', 'MESH', 'OMENS', 'MENU'], off = [8, 3, 0, 3, 8];
  lab.forEach((l, i) => {
    const cx = 48 + i * 96;
    blitArt(s, A.sigil, 0, cx - 14, 272 + off[i]);
    textC(s, F.runes, l, cx, 300 + off[i] + 1, i === 1 ? C.ember : C.dim);
  });
  return s;
}

function contactSheet(files) {
  const A = {}, F = {};
  for (const [k, v] of Object.entries(files)) {
    const name = path.basename(k).split('.')[0];
    if (k.endsWith('.art')) A[name] = readArt(v); else F[name] = decodeFont(v);
  }
  const W = 1460, H = 1240, sheet = new Pic(W, H);
  sheet.fill(0, 0, W, H, [24, 22, 24]);
  const label = (s, x, y) => text(sheet, F.carved, s, x, y, [140, 140, 140]);
  const scr = mockScreen(A, F);
  label('1X', 10, 6); scaled(sheet, scr, 10, 22, 1);
  label('2X', 500, 6); scaled(sheet, scr, 500, 22, 2);
  // the animated pictures at 1x on the ground, every frame
  label('EMBERS AND CANDLE 1X', 10, 352);
  const one = new Pic(480, 140); one.fill(0, 0, 480, 140, C.void);
  for (let f = 0; f < 6; f++) blitArt(one, A.embers, f, 2 + (f % 3) * 124, 6 + ((f / 3) | 0) * 66);
  for (let f = 0; f < 4; f++) blitArt(one, A.candle, f, 380 + (f % 2) * 24 + ((f / 2) | 0) * 50, 6 + (f % 2) * 66);
  scaled(sheet, one, 10, 368, 1);
  // fonts at 1x and 3x
  let y = 680;
  const sample = (f, s, col, k) => { const p = new Pic(textW(f, s), f.h); text(p, f, s, 0, 0, col); scaled(sheet, p, 10, y, k); y += f.h * k + 6; };
  label('CARVED.FNT 1X 3X', 10, y); y += 16;
  for (const k of [1, 3]) {
    sample(F.carved, 'ABCDEFGHIJKLMNOPQRSTUVWXYZ', C.bone, k);
    sample(F.carved, '0123456789 .-:/%+  SCAN 2.4 GHZ -67 DBM 12:04', C.bone, k);
  }
  label('RUNES.FNT 1X 3X', 10, y); y += 16;
  for (const k of [1, 3]) sample(F.runes, 'ABCDEFGHIJKLMNOPQRSTUVWXYZ', C.bone, k);
  // each picture at 4x on void, every frame
  y += 10;
  label('PICTURES 4X', 10, y); y += 16;
  let x = 10, rowH = 0;
  for (const name of ['frame', 'sigil', 'candle', 'embers', 'rule']) {
    const a = A[name];
    for (let f = 0; f < a.frames; f++) {
      const k = name === 'embers' ? 2 : name === 'rule' ? 4 : 4;
      const w = a.w * k, h = a.h * k;
      if (x + w > W - 10) { x = 10; y += rowH + 8; rowH = 0; }
      const p = new Pic(a.w, a.h); p.fill(0, 0, a.w, a.h, C.void); blitArt(p, a, f, 0, 0);
      scaled(sheet, p, x, y, k);
      x += w + 8; rowH = Math.max(rowH, h);
    }
  }
  return sheet;
}

// ---------------------------------------------------------------------------------------------------------------
function main(argv) {
  let out = path.join(ROOT, 'docs/v2/examples/grimoire'), sheet = null;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--out') out = path.resolve(argv[++i]);
    else if (argv[i] === '--sheet') sheet = path.resolve(argv[++i]);
    else { console.error('usage: node tools/gen-grimoire.mjs [--out DIR] [--sheet PNG]'); process.exit(2); }
  }
  const files = generate();
  for (const [rel, data] of Object.entries(files)) {
    const p = path.join(out, rel);
    fs.mkdirSync(path.dirname(p), { recursive: true });
    fs.writeFileSync(p, data);
    console.log(`${rel}  ${data.length} bytes`);
  }
  if (sheet) {
    const s = contactSheet(files);
    fs.mkdirSync(path.dirname(sheet), { recursive: true });
    fs.writeFileSync(sheet, encodePng(s.d, s.w, s.h, 1));
    console.log(`sheet ${sheet}`);
  }
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) main(process.argv.slice(2));
