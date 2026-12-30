// tools/v2-preview.mjs: the 2.0 twin of pack-preview, called by the community repository's checks.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { ROOT } from './_util.mjs';
import { loadModule } from './_v2wasm.mjs';
import { checkTheme } from '../../../tools/v2-preview.mjs';

const TOOL = path.join(ROOT, 'tools/v2-preview.mjs');
const run = (...a) => spawnSync('node', [TOOL, ...a], { encoding: 'utf8' });
const tmp = () => fs.mkdtempSync(path.join(os.tmpdir(), 'v2prev-'));
before(async () => { await loadModule(); });          // builds the wasm the CLI needs

test('accepts the gallery themes', () => {
  for (const [name, pal] of [['slick', 3], ['cvlt', 1], ['cosmic-muffin', 2], ['grimoire', 10], ['em3ritus', 10]]) {
    const out = tmp();
    const r = run(path.join(ROOT, 'docs/v2/examples', name), '--palette', String(pal), '--out', out);
    assert.equal(r.status, 0, r.stdout + r.stderr);
    const chk = JSON.parse(fs.readFileSync(path.join(out, 'check.json'), 'utf8'));
    assert.equal(chk.palette, pal);
    assert.equal(chk.screens.length, 12);
    assert.deepEqual(Object.keys(chk.meters), pal > 3 ? ['0', '1', '2', '3', String(pal)] : ['0', '1', '2', '3']);
    assert.ok(!chk.meters[pal].includes('red'), name + ': a screen is too slow under its own palette');
    const pngs = fs.readdirSync(out).filter((f) => f.endsWith('.png')).sort();
    assert.deepEqual(pngs, chk.screens.map((s) => s + '.png').sort());
    for (const f of pngs) assert.equal(fs.readFileSync(path.join(out, f)).subarray(0, 8).toString('hex'), '89504e470d0a1a0a');
  }
});

test('refuses a broken theme', () => {
  const dir = tmp(), out = path.join(tmp(), 'o');
  fs.cpSync(path.join(ROOT, 'docs/v2/examples/slick'), dir, { recursive: true });
  const t = JSON.parse(fs.readFileSync(path.join(dir, 'theme.json'), 'utf8'));
  t.format = 3;
  fs.writeFileSync(path.join(dir, 'theme.json'), JSON.stringify(t));
  const r = run(dir, '--palette', '0', '--out', out);
  assert.equal(r.status, 1, r.stdout + r.stderr);
  const lines = r.stdout.trim().split('\n');
  assert.equal(lines.length, 1);
  assert.ok(lines[0].startsWith('The device would refuse this theme:'), lines[0]);
  assert.equal(fs.existsSync(out), false);
});

test('refuses a slow screen', () => {
  const v2 = { load: () => ({ ok: true, screens: [{ id: 'scan' }, { id: 'menu' }] }), meter: (i) => ({ status: i === 1 ? 'red' : 'green' }) };
  assert.deepEqual(checkTheme(v2, new Map(), 3), { ok: false, line: 'The screen menu is too slow for the device under the SLICK palette.' });
});

test('usage', () => {
  const r = run();
  assert.equal(r.status, 2);
  assert.match(r.stderr, /10 GRIMOIRE/);
});

test('a palette by its id past the first four (10 GRIMOIRE) is drawn under that palette', () => {
  const a = tmp(), b = tmp();
  const slick = path.join(ROOT, 'docs/v2/examples/slick');
  assert.equal(run(slick, '--palette', '10', '--out', a).status, 0);
  assert.equal(run(slick, '--palette', '0', '--out', b).status, 0);
  assert.equal(JSON.parse(fs.readFileSync(path.join(a, 'check.json'), 'utf8')).palette, 10);
  assert.notDeepEqual(fs.readFileSync(path.join(a, 'scan.png')), fs.readFileSync(path.join(b, 'scan.png')));
});

test('an omitted palette means palette 0', () => {
  const out = tmp();
  const r = run(path.join(ROOT, 'docs/v2/examples/slick'), '--out', out);
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.equal(JSON.parse(fs.readFileSync(path.join(out, 'check.json'), 'utf8')).palette, 0);
});

test('refuses an oversize file before reading it', () => {
  const dir = tmp(), out = path.join(tmp(), 'o');
  fs.cpSync(path.join(ROOT, 'docs/v2/examples/slick'), dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'screens/zz.json'), Buffer.alloc(16385, 32));
  const r = run(dir, '--palette', '3', '--out', out);
  assert.equal(r.status, 1, r.stdout + r.stderr);
  assert.equal(r.stdout, 'The file screens/zz.json is too big for the device.\n');
  assert.equal(fs.existsSync(out), false);
});

test('runs when called through a symlinked path (no silent exit 0)', () => {
  const link = path.join(tmp(), 'tools-link');
  fs.symlinkSync(path.join(ROOT, 'tools'), link);
  const out = path.join(tmp(), 'o');
  const r = spawnSync('node', [path.join(link, 'v2-preview.mjs'), path.join(ROOT, 'docs/v2/examples/slick'), '--palette', '3', '--out', out], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.ok(fs.existsSync(path.join(out, 'check.json')), 'check.json missing: the tool did not run');
});
