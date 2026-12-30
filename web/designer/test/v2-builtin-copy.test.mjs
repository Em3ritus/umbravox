// Designer 2.0 stage (a), task 6: tools/assemble-designer.sh puts the built-in v2 theme's JSON in the site
// (designer/v2/builtin/), and that copy loads through the bridge to the goldens' render FNVs.
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { ROOT } from './_util.mjs';
import { loadModule, walk, loadFiles, str, fb, fnv, ids } from './_v2wasm.mjs';

let M, tmp;
before(async () => {
  M = await loadModule();
  tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'uv2-site-'));
  const a = spawnSync('bash', [path.join(ROOT, 'tools/assemble-designer.sh'), tmp], { encoding: 'utf8' });
  assert.equal(a.status, 0, a.stdout + a.stderr);
});
after(() => { if (tmp) fs.rmSync(tmp, { recursive: true, force: true }); });

test('site copy has the same files as ui/v2/builtin', () => {
  const copy = walk(path.join(tmp, 'designer/v2/builtin'));
  const src = walk(path.join(ROOT, 'ui/v2/builtin'));
  assert.deepEqual(Object.keys(copy), Object.keys(src));
  for (const k of Object.keys(src)) assert.ok(copy[k].equals(src[k]), k);
});

test('site copy loads and renders to the goldens\' builtin FNVs', () => {
  const g = JSON.parse(fs.readFileSync(path.join(ROOT, 'sim/v2_goldens.json'), 'utf8'));
  const r = loadFiles(walk(path.join(tmp, 'designer/v2/builtin')));
  assert.equal(r.ok, 1, r.why);
  assert.deepEqual(ids().sort(), Object.keys(g.themes.builtin).sort());
  for (let i = 0; i < M._uv2_screen_count(); i++) {
    const id = str(M._uv2_screen_id(i));
    assert.equal(fnv(fb(i, g.palette)), g.themes.builtin[id].fnv, id);
  }
});

test('site copy has the blank theme (designer/v2/blank/) beside the built-in, and the page wires its button', () => {
  const copy = walk(path.join(tmp, 'designer/v2/blank'));
  const src = walk(path.join(ROOT, 'docs/v2/examples/blank'));
  assert.ok(copy['theme.json'], 'theme.json');
  assert.deepEqual(Object.keys(copy), Object.keys(src));
  assert.equal(loadFiles(copy).ok, 1);
  assert.match(fs.readFileSync(path.join(ROOT, 'web/designer/v2/index.html'), 'utf8'), /id="blank"/);
  assert.match(fs.readFileSync(path.join(ROOT, 'web/designer/v2/js/viewer.js'), 'utf8'), /\$\('blank'\)[\s\S]{0,200}\.\.\/blank\//);
});

// Stage 8: the gallery themes (docs/v2/examples/slick, cvlt, cosmic-muffin, grimoire) are starting points: copied beside the built-in
// (designer/v2/gallery/<folder>/), each loads, and the page's Gallery picker lists them and fetches ../gallery/<folder>/.
test('site copy has the gallery themes (designer/v2/gallery/<folder>/), and the page offers each in its Gallery picker', () => {
  const html = fs.readFileSync(path.join(ROOT, 'web/designer/v2/index.html'), 'utf8');
  for (const f of ['slick', 'cvlt', 'cosmic-muffin', 'grimoire', 'em3ritus']) {
    const copy = walk(path.join(tmp, 'designer/v2/gallery', f));
    const src = walk(path.join(ROOT, 'docs/v2/examples', f));
    assert.ok(copy['theme.json'], `${f}: theme.json`);
    assert.deepEqual(Object.keys(copy).sort(), Object.keys(src).sort(), f);
    assert.equal(loadFiles(copy).ok, 1, `${f} loads`);
    assert.match(html, new RegExp(`<option value="${f}"[^>]*data-palette="\\d+"`), `${f} option with its palette`);
  }
  assert.match(html, /<select id="gallery"/);
  assert.match(fs.readFileSync(path.join(ROOT, 'web/designer/v2/js/viewer.js'), 'utf8'), /\$\('gallery'\)[\s\S]{0,400}\.\.\/gallery\//);
});
