// tools/gen-grimoire.mjs: GRIMOIRE's fonts and pictures are drawn in code. The script must be repeatable (byte-identical
// output), the committed files must be what it makes, every file must fit the device's caps, and each font must hold
// every glyph the theme writes.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { ROOT } from './_util.mjs';
import { readArt, MAX_ART, artBytes } from '../js/artfmt.js';
import { decodeFont, MAX_FONT } from '../js/fontfmt.js';

const SCRIPT = path.join(ROOT, 'tools/gen-grimoire.mjs');
const EXAMPLE = path.join(ROOT, 'docs/v2/examples/grimoire');
const FILES = ['art/frame.art', 'art/rule.art', 'art/sigil.art', 'art/candle.art', 'art/embers.art', 'fonts/carved.fnt', 'fonts/runes.fnt'];
const ART_TOTAL_MAX = 393216;

function run() {
  const out = fs.mkdtempSync(path.join(os.tmpdir(), 'uvx-grimoire-'));
  const r = spawnSync(process.execPath, [SCRIPT, '--out', out], { encoding: 'utf8' });
  assert.equal(r.status, 0, `gen-grimoire failed:\n${r.stdout}${r.stderr}`);
  return out;
}
const bytes = (dir, f) => new Uint8Array(fs.readFileSync(path.join(dir, f)));

test('the generator run twice writes byte-identical files, and the committed files are its output', () => {
  const a = run(), b = run();
  for (const f of FILES) {
    assert.deepEqual(bytes(a, f), bytes(b, f), `${f} differs between two runs`);
    assert.deepEqual(bytes(EXAMPLE, f), bytes(a, f), `${f} in docs/v2/examples/grimoire is stale: re-run tools/gen-grimoire.mjs`);
  }
});

test('every file is under its cap and the pictures together are under the art total', () => {
  let total = 0;
  for (const f of FILES) {
    const n = fs.statSync(path.join(EXAMPLE, f)).size;
    if (f.endsWith('.art')) { assert.ok(n <= MAX_ART, `${f} is ${n} bytes`); total += n; }
    else assert.ok(n <= MAX_FONT, `${f} is ${n} bytes`);
  }
  assert.ok(total <= ART_TOTAL_MAX, `art comes to ${total} bytes`);
});

test('the pictures have the planned sizes, frames and timing', () => {
  const want = {
    'art/frame.art': [18, 18, 1], 'art/rule.art': [240, 6, 1], 'art/sigil.art': [28, 28, 1],
    'art/candle.art': [16, 40, 4, 120], 'art/embers.art': [120, 60, 6, 100],
  };
  for (const [f, [w, h, frames, delay]] of Object.entries(want)) {
    const b = bytes(EXAMPLE, f), a = readArt(b);
    assert.deepEqual([a.w, a.h, a.frames], [w, h, frames], f);
    assert.equal(b.length, artBytes(w, h, frames, a.ncol), f);
    if (delay) assert.ok(a.delays.every((d) => d === delay), `${f} delays ${a.delays}`);
    assert.ok(a.transparent, `${f} keeps index 0 for "not drawn"`);
  }
  // the frame is a nine-slice [6,6,6,6]: a middle is left to repeat on both axes
  const fr = readArt(bytes(EXAMPLE, 'art/frame.art'));
  assert.ok(fr.w > 12 && fr.h > 12);
});

function lit(g) { return g.rows.some((r) => r !== 0); }

test('carved.fnt is 12 px and holds A-Z, 0-9, .-:/%+ and space', () => {
  const f = decodeFont(bytes(EXAMPLE, 'fonts/carved.fnt'));
  assert.equal(f.h, 12);
  for (const ch of 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:/%+') {
    const g = f.glyphs[ch.charCodeAt(0) - 32];
    assert.ok(g.w > 0 && lit(g) && g.adv > g.w, `carved glyph ${ch}`);
  }
  assert.ok(f.glyphs[0].adv > 0, 'space advances');
  const shapes = new Set([...'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'].map((c) => f.glyphs[c.charCodeAt(0) - 32].rows.join(',')));
  assert.equal(shapes.size, 36, 'every letter and digit is its own shape');
});

test('runes.fnt is 9 px with one distinct rune per letter A-Z', () => {
  const f = decodeFont(bytes(EXAMPLE, 'fonts/runes.fnt'));
  assert.equal(f.h, 9);
  const shapes = new Set();
  for (const ch of 'ABCDEFGHIJKLMNOPQRSTUVWXYZ') {
    const g = f.glyphs[ch.charCodeAt(0) - 32];
    assert.ok(g.w > 0 && lit(g) && g.adv > g.w, `rune ${ch}`);
    shapes.add(g.rows.join(','));
  }
  assert.equal(shapes.size, 26);
  assert.ok(f.glyphs[0].adv > 0, 'space advances');
});

// Option B (owner, 2026-12-29): the bottom bar has a rune of its own per tab and plain words, the crown counts nodes.
test('the bars: five different runes over readable words, the node count, and the channel bars inside their frame', () => {
  const load = (f) => JSON.parse(fs.readFileSync(path.join(ROOT, 'docs/v2/examples/grimoire', f), 'utf8')).blocks;
  const altar = load('sets/altar.json'), buttons = altar.filter((b) => b.type === 'button');
  assert.deepEqual(buttons.map((b) => [b.label, b.font]), ['scan', 'codex', 'mesh', 'omens', 'menu'].map((l) => [l, 'carved.fnt']));
  const marks = altar.filter((b) => b.type === 'text' && b.font === 'runes.fnt');
  assert.equal(new Set(marks.map((b) => b.text)).size, 5);
  marks.forEach((m, i) => assert.ok(m.rect[0] >= buttons[i].rect[0] && m.rect[0] + m.rect[2] <= buttons[i].rect[0] + buttons[i].rect[2]));
  assert.ok(load('sets/crown.json').some((b) => b.source === 'mesh.nodes' && b.template === '{} NODES'));
  const scan = load('screens/scan.json'), s = scan.find((b) => b.type === 'spectrum').rect;
  const f = scan.find((b) => b.frame && b.rect[0] < s[0] && b.rect[1] < s[1] && b.rect[0] + b.rect[2] > s[0] + s[2] && b.rect[1] + b.rect[3] > s[1] + s[3]);
  assert.ok(f, 'a frame block surrounds the spectrum');
});
