// Designer 2.0 stage (d), task 5: the Example starting point (docs/v2/examples/blocks-demo).
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2, tmp;
before(async () => {
  v2 = createV2(await loadModule());
  tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'uv2-ex-'));
  const a = spawnSync('bash', [path.join(ROOT, 'tools/assemble-designer.sh'), tmp], { encoding: 'utf8' });
  assert.equal(a.status, 0, a.stdout + a.stderr);
});
after(() => { if (tmp) fs.rmSync(tmp, { recursive: true, force: true }); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));

test('example_loads_strict', () => {
  const ed = createEditor(entries(path.join(ROOT, 'docs/v2/examples/blocks-demo')), v2);
  assert.equal(ed.result.ok, true);
  assert.equal(ed.result.problems.length, 0);
});

test('example_copied: site copy equals the source byte for byte, and the page wires its button', () => {
  const copy = walk(path.join(tmp, 'designer/v2/example'));
  const src = walk(path.join(ROOT, 'docs/v2/examples/blocks-demo'));
  assert.ok(copy['theme.json'], 'theme.json');
  assert.deepEqual(Object.keys(copy).sort(), Object.keys(src).sort());
  for (const k of Object.keys(src)) assert.ok(copy[k].equals(src[k]), k);
  assert.match(fs.readFileSync(path.join(ROOT, 'web/designer/v2/index.html'), 'utf8'), /id="example"/);
  assert.match(fs.readFileSync(path.join(ROOT, 'web/designer/v2/js/viewer.js'), 'utf8'), /\$\('example'\)[\s\S]{0,200}\.\.\/example\//);
});
