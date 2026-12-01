// Designer 2.0 stage (c1), task 3: the rows of the screens panel (pure; the page wiring is checked in a browser).
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { screenRows } from '../v2/js/screens.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const fresh = () => createEditor(entries(path.join(ROOT, 'docs/v2/examples/blank')), v2);
const manifestOf = (ed) => JSON.parse(new TextDecoder().decode(ed.files().get('theme.json').bytes));

test('blank: 11 rows, scan is start, menu is menu, none plain, none unreachable', () => {
  const ed = fresh(), rows = screenRows(ed.result, manifestOf(ed));
  assert.equal(rows.length, 11);
  assert.deepEqual(rows.filter((r) => r.start).map((r) => r.id), ['scan']);
  assert.deepEqual(rows.filter((r) => r.menu).map((r) => r.id), ['menu']);
  assert.equal(rows.some((r) => r.plain), false);
  assert.equal(rows.some((r) => r.unreachable), false);
  assert.equal(rows[0].screen, 0);
});

test('blank + addScreen(about): about is plain and unreachable', () => {
  const ed = fresh(), r = ed.addScreen('about');
  assert.equal(r.ok, true, r.reason);
  const rows = screenRows(ed.result, manifestOf(ed)), a = rows.find((x) => x.id === 'about');
  assert.equal(rows.length, 12);
  assert.equal(a.plain, true);
  assert.equal(a.unreachable, true);
  assert.equal(rows.filter((x) => x.unreachable).length, 1);
});
