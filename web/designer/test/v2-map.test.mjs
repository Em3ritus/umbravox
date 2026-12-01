// Designer 2.0 stage (c2), task 8: the navigation map layout (pure) over the loader's nav() and the editor's labels.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { layoutMap } from '../v2/js/map.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

const BLANK = path.join(ROOT, 'docs/v2/examples/blank');
const dec = new TextDecoder(), enc = new TextEncoder();
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const jsonOf = (e, p) => JSON.parse(dec.decode(e.get(p).bytes));
const put = (e, p, o) => { const b = enc.encode(JSON.stringify(o)); e.set(p, { bytes: b, size: b.length }); };
const build = (e) => {
  const ed = createEditor(e, v2), nav = v2.nav();
  const map = layoutMap(ed.result.screens, nav, ed.result.start, (from, block) => (ed.blocks(from)[block] || {}).label || '');
  return { ed, nav, map };
};
const box = (m, id) => m.boxes.find((b) => b.id === id);

test('blank: columns by tap distance, none red, scan to menu is labelled by the MENU button', () => {
  const { ed, map } = build(entries(BLANK));
  assert.equal(box(map, 'scan').col, 0);
  assert.equal(box(map, 'menu').col, 1);
  for (const id of ['codex', 'domain', 'mesh', 'omens', 'echoes', 'attune', 'aspect', 'files']) assert.equal(box(map, id).col, 2, id);
  assert.equal(box(map, 'detail').col, 3);
  assert.ok(map.boxes.every((b) => !b.red));
  assert.equal(box(map, 'scan').start, true);
  assert.ok(map.arrows.every((a) => a.from !== a.to));
  const a = map.arrows.find((x) => box(map, 'scan').i === x.from && box(map, 'menu').i === x.to);
  assert.ok(a && a.labels.length >= 1);
  assert.ok(/menu/i.test(a.labels[0]), a.labels[0]);
  const b = box(map, 'menu');
  assert.equal(b.w, 112); assert.equal(b.h, 36);
  assert.equal(box(map, 'scan').x, 8); assert.equal(b.x, 8 + 160);
  assert.ok(ed.result.screens.length === map.boxes.length);
});

test('an unlisted screen is red in the last column; go: naming no file draws no arrow', () => {
  const e = entries(BLANK);
  const th = jsonOf(e, 'theme.json'); th.screens.push('extra'); put(e, 'theme.json', th);
  put(e, 'screens/extra.json', { bg: 'void', blocks: [{ include: 'bar' }] });
  const codex = jsonOf(e, 'screens/codex.json');
  const menu = jsonOf(e, 'screens/menu.json');
  const btn = JSON.parse(JSON.stringify(menu.blocks.find((x) => x.on_tap === 'go:codex')));
  btn.on_tap = 'go:extra2'; codex.blocks.push(btn); put(e, 'screens/codex.json', codex);
  const { ed, map } = build(e);
  assert.equal(ed.result.ok, false);
  assert.equal(ed.result.drawable, true);
  const x = box(map, 'extra');
  assert.equal(x.red, true);
  assert.equal(x.col, Math.max(...map.boxes.filter((b) => !b.red).map((b) => b.col)) + 1);
  assert.ok(map.arrows.every((a) => a.to >= 0 && a.to < map.boxes.length && a.to !== x.i));
});

test('merge: two buttons scan to menu give one arrow with two labels; holds only if all are holds', () => {
  const screens = [{ id: 'a' }, { id: 'b' }];
  const nav = { edges: [{ from: 0, to: 1, block: 0, hold: true }, { from: 0, to: 1, block: 1, hold: false }, { from: 1, to: 1, block: 0, hold: false }],
    reachable: [true, true] };
  const m = layoutMap(screens, nav, 0, (f, b) => 'L' + b);
  assert.equal(m.arrows.length, 1);
  assert.deepEqual(m.arrows[0].labels, ['L0', 'L1']);
  assert.equal(m.arrows[0].hold, false);
  const m2 = layoutMap(screens, { edges: [nav.edges[0]], reachable: [true, true] }, 0, () => 'x');
  assert.equal(m2.arrows[0].hold, true);
});

test('M6: an A->B and a B->A arrow lie on different segments and their labels do not overlap', () => {
  const screens = [{ id: 'a' }, { id: 'b' }, { id: 'c' }];
  const nav = { edges: [{ from: 0, to: 1, block: 0, hold: false }, { from: 1, to: 0, block: 0, hold: false },
    { from: 0, to: 2, block: 1, hold: false }, { from: 2, to: 0, block: 0, hold: false }], reachable: [true, true, true] };
  const m = layoutMap(screens, nav, 0, (f, b) => `${f}-${b}`);
  assert.equal(m.arrows.length, 4);
  for (const [p, q] of [[0, 1], [0, 2]]) {
    const f = m.arrows.find((a) => a.from === p && a.to === q), r = m.arrows.find((a) => a.from === q && a.to === p);
    assert.ok(f.line && r.line && f.label && r.label);
    const near = (u, v) => Math.abs(u - v) < 4;
    const same = near(f.line.x1, r.line.x2) && near(f.line.y1, r.line.y2) && near(f.line.x2, r.line.x1) && near(f.line.y2, r.line.y1);
    assert.ok(!same, 'same segment');
    assert.ok(Math.abs(f.label.y - r.label.y) >= 10 || Math.abs(f.label.x - r.label.x) >= 40, 'labels overlap');
  }
  // a one-way edge is unchanged: the box edges' midpoints
  const one = layoutMap(screens, { edges: [nav.edges[0]], reachable: [true, true, true] }, 0, () => 'x').arrows[0];
  const b = m.boxes;
  assert.equal(one.line.y1, b[0].y + b[0].h / 2);
  assert.equal(one.line.y2, b[1].y + b[1].h / 2);
});
