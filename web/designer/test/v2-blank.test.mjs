// Designer 2.0 stage (c1), task 1: the plain blank theme (docs/v2/examples/blank) loads clean in the device loader.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));

test('the blank theme loads clean: 11 screens, named BLANK, no problems', () => {
  const ed = createEditor(entries(path.join(ROOT, 'docs/v2/examples/blank')), v2);
  assert.equal(ed.result.ok, true);
  assert.equal(ed.result.problems.length, 0);
  assert.equal(ed.result.screens.length, 11);
  assert.equal(ed.result.name, 'BLANK');
});
