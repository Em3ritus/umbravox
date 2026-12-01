// Designer 2.0 stage (a), task 1: ui/v2 is in the designer's wasm build, and v1's exports survive it.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import { ROOT } from './_util.mjs';

const V1_EXPORTS = ['_uv_load_pack', '_uv_clear_packs', '_uv_theme_count', '_uv_render', '_uv_render_ws', '_uv_render_engine',
  '_uv_ws_width', '_uv_ws_height', '_uv_width', '_uv_height', '_uv_error', '_uv_art_check', '_uv_font_check', '_uv_load_media', '_uv_meter'];

test('sim/Makefile V2_SRC lists every ui/v2/*.cpp', () => {
  const r = spawnSync('make', ['-s', '-C', path.join(ROOT, 'sim'), '--eval', 'p: ; @echo $(V2_SRC)', 'p'], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stderr);
  const got = r.stdout.trim().split(/\s+/).filter(Boolean).map((p) => p.replace(/^\.\.\//, '')).sort();
  const want = fs.readdirSync(path.join(ROOT, 'ui/v2')).filter((f) => f.endsWith('.cpp')).map((f) => `ui/v2/${f}`).sort();
  assert.ok(want.length > 0);
  assert.deepEqual(got, want);
});

test('the wasm still exports every v1 function after ui/v2 joins the build', async () => {
  const b = spawnSync('bash', [path.join(ROOT, 'tools/build-designer-wasm.sh')], { encoding: 'utf8' });
  assert.equal(b.status, 0, b.stdout + b.stderr);
  const M = await (await import(pathToFileURL(path.join(ROOT, 'web/designer/wasm/uv_preview.js')).href)).default();
  for (const name of V1_EXPORTS) assert.equal(typeof M[name], 'function', name);
});

test('the designer page has the sets controls', () => {
  const html = fs.readFileSync(path.join(ROOT, 'web/designer/v2/index.html'), 'utf8');
  for (const id of ['setname', 'setmake', 'setpick', 'setinclude', 'setdetach', 'setnote']) assert.match(html, new RegExp(`id="${id}"`), id);
});
