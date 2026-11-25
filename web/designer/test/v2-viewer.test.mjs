// Designer 2.0 viewer: bridge.js (no DOM) over the real wasm: a refusal, then a good load, drawing and the meter.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { loadModule, walk } from './_v2wasm.mjs';
import { createV2 } from '../v2/js/bridge.js';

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
  for (const k of ['entry', 'slow', 'budgetEntry', 'budgetSlow']) assert.equal(typeof m[k], 'number');
  assert.equal(v2.render(99, 0), null);
  assert.equal(v2.meter(99, 0), null);
});

test('after a refusal nothing draws', () => {
  v2.load(asFiles({ 'theme.json': Buffer.from('nope') }));
  assert.equal(v2.render(0, 0), null);
});
