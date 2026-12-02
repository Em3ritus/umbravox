// Designer 2.0 viewer: bridge.js (no DOM) over the real wasm: a refusal, then a good load, drawing and the meter.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { loadModule, walk } from './_v2wasm.mjs';
import { createV2, problemLine } from '../v2/js/bridge.js';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

const asFiles = (o) => new Map(Object.entries(o).map(([k, b]) => [k, { bytes: b, size: b.length }]));

test('a refusal has a reason and no screens, then a good theme loads 12 screens', () => {
  const bad = v2.load(asFiles({ 'theme.json': Buffer.from('not json') }));
  assert.equal(bad.ok, false);
  assert.ok(bad.why.length > 0);
  assert.deepEqual(bad.screens, []);
  const good = v2.load(asFiles(walk(path.join(ROOT, 'ui/v2/builtin'))));
  assert.equal(good.ok, true, good.why);
  assert.equal(good.screens.length, 12);
  assert.equal(good.name, 'UMBRAVOX');
  assert.equal(good.author, 'Em3ritus');
  assert.ok(good.start >= 0);
  assert.equal(typeof good.screens[0].id, 'string');
});

test('render gives 480x320 RGBA, meter gives a status and budgets, palettes are named', () => {
  assert.ok(v2.palettes().length > 0);
  const img = v2.render(0, 0);
  assert.equal(img.width, 480); assert.equal(img.height, 320);
  assert.equal(img.data.length, 480 * 320 * 4);
  assert.ok(img.data.some((b, i) => i % 4 !== 3 && b !== 0), 'not all black');
  assert.ok(img.data.every((b, i) => i % 4 !== 3 || b === 255), 'opaque');
  const m = v2.meter(0, 0);
  assert.ok(['green', 'amber', 'red'].includes(m.status));
  for (const k of ['entry', 'slow', 'avg', 'budgetEntry', 'budgetSlow', 'budgetAvg']) assert.equal(typeof m[k], 'number');
  assert.equal(v2.render(99, 0), null);
  assert.equal(v2.meter(99, 0), null);
});

test('after a refusal nothing draws', () => {
  v2.load(asFiles({ 'theme.json': Buffer.from('nope') }));
  assert.equal(v2.render(0, 0), null);
});

test('a refused draft lists every problem and still draws every screen', () => {
  const files = walk(path.join(ROOT, 'ui/v2/builtin'));
  files['screens/menu.json'] = Buffer.from(files['screens/menu.json'].toString().replace('"blocks"', '"colour":1,"blocks"'));
  delete files['screens/echoes.json'];
  const r = v2.load(asFiles(files));
  assert.equal(r.ok, false);
  assert.equal(r.drawable, true);
  assert.ok(r.problems.length >= 2);
  const rows = r.problems.map(problemLine);
  assert.equal(rows.length, r.problems.length);
  assert.ok(rows.every((t) => t.length > 0));
  assert.ok(rows.some((t) => t.includes('unknown key "colour"')));
  assert.ok(r.screens.length >= 11);
  for (let i = 0; i < r.screens.length; i++) assert.ok(v2.render(i, 0), 'screen ' + i);
});

test('problemLine shows the file, item and key only when set', () => {
  assert.equal(problemLine({ file: 'screens/menu.json', screen: 3, item: 2, child: -1, key: 'rect', reason: 'bad rect' }), 'screens/menu.json \u00b7 item 2 \u00b7 rect: bad rect');
  assert.equal(problemLine({ file: '', screen: -1, item: -1, child: -1, key: '', reason: 'engine screen "echoes" missing' }), 'engine screen "echoes" missing');
  assert.equal(problemLine({ file: 'theme.json', screen: -1, item: -1, child: -1, key: 'start', reason: 'r' }), 'theme.json \u00b7 start: r');
  assert.equal(problemLine({ file: 'a.json', screen: 0, item: 0, child: -1, key: '', reason: 'r' }), 'a.json \u00b7 item 0: r');
});
