// Designer 2.0 stage (a), task 5: the uv2_* bridge in the designer's wasm gives the device loader's verdict, the device
// runner's pixels and the meter, over the same corpus (sim/v2_cases) and goldens (sim/v2_goldens.json) the host tests use.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import { ROOT } from './_util.mjs';

let M;
before(async () => {
  const b = spawnSync('bash', [path.join(ROOT, 'tools/build-designer-wasm.sh')], { encoding: 'utf8' });
  assert.equal(b.status, 0, b.stdout + b.stderr);
  M = await (await import(pathToFileURL(path.join(ROOT, 'web/designer/wasm/uv_preview.js')).href)).default();
});

const W = 480, H = 320;
const walk = (dir, rel = '') => {
  const out = {};
  for (const n of fs.readdirSync(path.join(dir, rel)).sort()) {
    const r = rel ? `${rel}/${n}` : n;
    if (fs.statSync(path.join(dir, r)).isDirectory()) Object.assign(out, walk(dir, r));
    else out[r] = fs.readFileSync(path.join(dir, r));
  }
  return out;
};
const NOT_THEME = new Set(['expect', 'io', 'remove']);
const CASES = path.join(ROOT, 'sim/v2_cases');

// base/ overlaid by the case's files, minus `remove`; io: {size: {path: n}, fail: Set}.
function buildCase(name) {
  const files = walk(path.join(CASES, 'base'));
  const dir = path.join(CASES, name);
  const over = walk(dir);
  for (const [p, d] of Object.entries(over)) if (!NOT_THEME.has(p)) files[p] = d;
  const text = (f) => (fs.existsSync(path.join(dir, f)) ? fs.readFileSync(path.join(dir, f), 'utf8') : '');
  for (const l of text('remove').split('\n').map((s) => s.trim()).filter(Boolean)) delete files[l];
  const io = { size: {}, fail: new Set() };
  for (const l of text('io').split('\n').map((s) => s.trim()).filter(Boolean)) {
    const [k, p, n] = l.split(/\s+/);
    if (k === 'size') io.size[p] = Number(n); else if (k === 'fail') io.fail.add(p);
  }
  return { files, io, expect: text('expect').trim() };
}

function addFile(p, data, size = data.length, n = data.length) {
  const ptr = M._malloc(Math.max(1, data.length));
  M.HEAPU8.set(data, ptr);
  const s = M._malloc(Buffer.byteLength(p) + 1);
  M.HEAPU8.set(Buffer.concat([Buffer.from(p), Buffer.from([0])]), s);
  M._uv2_add_file(s, ptr, n, size);
  M._free(s); M._free(ptr);
}
function loadFiles(files, io = { size: {}, fail: new Set() }) {
  M._uv2_clear();
  for (const [p, d] of Object.entries(files)) {
    if (io.fail.has(p)) addFile(p, d, d.length, -1);          // n < 0: a read of this file fails with an I/O error
    else addFile(p, d, p in io.size ? io.size[p] : d.length);
  }
  const ok = M._uv2_load();
  return { ok, why: M.UTF8ToString(M._uv2_why()) };
}
const str = (p) => M.UTF8ToString(p);
const fb = (screen, pal) => {
  const p = M._uv2_render(screen, pal);
  return p ? Buffer.from(M.HEAPU8.slice(p, p + W * H * 2)) : null;
};
function fnv(buf) {
  let h = 2166136261;
  for (const b of buf) h = Math.imul(h ^ b, 16777619) >>> 0;
  return h.toString(16).padStart(8, '0');
}
const ids = () => Array.from({ length: M._uv2_screen_count() }, (_, i) => str(M._uv2_screen_id(i)));

test('corpus_parity: every sim/v2_cases case gives the device loader\'s verdict', () => {
  const names = fs.readdirSync(CASES).filter((n) => n !== 'base' && fs.statSync(path.join(CASES, n)).isDirectory());
  assert.ok(names.length > 40);
  for (const n of names) {
    const c = buildCase(n);
    const r = loadFiles(c.files, c.io);
    assert.equal(r.ok ? 'ok' : r.why, c.expect, n);
    assert.equal(r.ok, c.expect === 'ok' ? 1 : 0, n);
  }
});

test('goldens_parity: render FNV and meter equal sim/v2_goldens.json', () => {
  const g = JSON.parse(fs.readFileSync(path.join(ROOT, 'sim/v2_goldens.json'), 'utf8'));
  const themes = {
    'blocks-demo': walk(path.join(ROOT, 'docs/v2/examples/blocks-demo')),
    builtin: walk(path.join(ROOT, 'ui/v2/builtin')),
  };
  for (const [name, files] of Object.entries(themes)) {
    assert.equal(loadFiles(files).ok, 1, name + ': ' + M.UTF8ToString(M._uv2_why()));
    assert.deepEqual(ids().sort(), Object.keys(g.themes[name]).sort(), name);
    for (let i = 0; i < M._uv2_screen_count(); i++) {
      const id = str(M._uv2_screen_id(i)), want = g.themes[name][id];
      assert.equal(fnv(fb(i, g.palette)), want.fnv, `${name}/${id} fnv`);
      const st = M._uv2_meter(i, g.palette);
      assert.equal(['green', 'amber', 'red'][st], want.status, `${name}/${id} status`);
      assert.equal(M._uv2_meter_value(0), want.entry, `${name}/${id} entry`);
      assert.equal(M._uv2_meter_value(1), want.slow, `${name}/${id} slow`);
    }
  }
});

test('second_load_resets: files, theme, screens, render', () => {
  const demo = walk(path.join(ROOT, 'docs/v2/examples/blocks-demo'));
  assert.equal(loadFiles(demo).ok, 1);
  assert.ok(M._uv2_screen_count() > 0);
  assert.ok(fb(0, 0));
  const c = buildCase('screen-bad-id');
  assert.equal(loadFiles(c.files, c.io).ok, 0);
  assert.equal(M._uv2_screen_count(), 0);
  assert.equal(M._uv2_render(0, 0), 0);
  assert.equal(M._uv2_meter(0, 0), -1);
  assert.equal(str(M._uv2_name()), '');
  assert.equal(loadFiles(walk(path.join(ROOT, 'ui/v2/builtin'))).ok, 1);
  assert.equal(M._uv2_screen_count(), 12);
  assert.equal(M._uv2_render(12, 0), 0);
  assert.equal(M._uv2_render(0, 9999), 0);
  M._uv2_clear();
  assert.equal(M._uv2_screen_count(), 0);   // clear forgets the theme too
});

test('palette_switch: pixels differ, verdict and meter status do not', () => {
  assert.equal(loadFiles(walk(path.join(ROOT, 'ui/v2/builtin'))).ok, 1);
  assert.ok(M._uv2_palette_count() >= 2);
  assert.ok(str(M._uv2_palette_name(0)).length > 0);
  const scan = ids().indexOf('scan');
  const a = fb(scan, 0), b = fb(scan, 1);
  assert.notEqual(fnv(a), fnv(b));
  const s0 = M._uv2_meter(scan, 0), s1 = M._uv2_meter(scan, 1);
  assert.equal(s0, s1);
  assert.equal(fnv(fb(scan, 0)), fnv(a));    // back to palette 0 gives palette 0's pixels again
  assert.equal(M._uv2_load(), 1);
  assert.equal(M._uv2_meter(scan, 0), s0);
});

test('oversize_file: size 50 MB with n 16 gets the loader\'s over-cap reason', () => {
  const c = buildCase('art-over-cap');
  const r = loadFiles(c.files, { size: { 'art/big.art': 50 * 1024 * 1024 }, fail: new Set() });
  assert.equal(r.ok, 0);
  assert.equal(r.why, 'art/big.art over 196608 bytes');
  M._uv2_clear();
  addFileSet(c.files, 'art/big.art', 50 * 1024 * 1024, 16);
  assert.equal(M._uv2_load(), 0);
  assert.equal(str(M._uv2_why()), 'art/big.art over 196608 bytes');
});

function addFileSet(files, special, size, n) {
  for (const [p, d] of Object.entries(files)) {
    if (p === special) addFile(p, d.subarray(0, n), size, n); else addFile(p, d);
  }
}

test('summary: name, author and start', () => {
  assert.equal(loadFiles(walk(path.join(ROOT, 'ui/v2/builtin'))).ok, 1);
  assert.ok(str(M._uv2_name()).length > 0);
  assert.ok(M._uv2_start() >= 0 && M._uv2_start() < 12);
  assert.equal(M._uv2_screen_engine(ids().indexOf('scan')), 0);
});

// A .art of w x h, one frame, 4 colours, pixel (x,y) = index ((x+y)%3)+1 except x == 0 -> 0 (sim/artfix.h).
function makeArt(w, h) {
  const PAL = [0x0000, 0xF800, 0x07E0, 0x001F];
  const d = [0x55, 0x56, 0x41, 0x52, 1, 0, w & 255, w >> 8, h & 255, h >> 8, 1, 0, 4, 0, 0, 0];
  for (const c of PAL) d.push(c & 255, c >> 8);
  d.push(100, 0);
  const px = new Array(Math.ceil((w * h) / 2)).fill(0);
  for (let i = 0; i < w * h; i++) {
    const x = i % w, y = Math.floor(i / w), v = x === 0 ? 0 : ((x + y) % 3) + 1;
    px[i >> 1] |= i & 1 ? v : v << 4;
  }
  return { bytes: Buffer.from([...d, ...px]), PAL };
}

test('art_is_drawn: a picture block shows its art; the same theme without the art block does not', () => {
  const plain = buildCase('ok-plain-screen').files;
  const { bytes, PAL } = makeArt(16, 12);
  const withArt = { ...plain,
    'theme.json': Buffer.from(plain['theme.json'].toString().replace(/\}$/, ',"art":["a.art"]}')),
    'screens/x.json': Buffer.from('{"blocks":[{"type":"picture","rect":[100,100,16,12],"art":"a.art"}]}'),
    'art/a.art': bytes };
  const noArt = { ...plain, 'screens/x.json': Buffer.from('{"blocks":[{"type":"text","rect":[8,8,40,12],"text":"X"}]}') };
  assert.equal(loadFiles(withArt).ok, 1, M.UTF8ToString(M._uv2_why()));
  const x = ids().indexOf('x');
  const a = fb(x, 0);
  assert.ok(a);
  for (let yy = 0; yy < 12; yy++) for (let xx = 1; xx < 16; xx++) {
    const o = ((100 + yy) * W + 100 + xx) * 2;
    assert.equal(a[o] | (a[o + 1] << 8), PAL[((xx + yy) % 3) + 1], `pixel ${xx},${yy}`);
  }
  assert.ok(M._uv2_meter(x, 0) >= 0);
  assert.equal(loadFiles(noArt).ok, 1);
  const b = fb(ids().indexOf('x'), 0);
  assert.notEqual(fnv(a), fnv(b));
});

test('read_bounded: more bytes sent than the loader\'s cap is refused, never copied past it', () => {
  const plain = buildCase('ok-plain-screen').files;
  // size says 10 (under the cap) but 300000 bytes were sent: the read must not copy them into the loader's scratch.
  const r = loadFiles({ ...plain, 'screens/x.json': Buffer.alloc(300000, 0x20) }, { size: { 'screens/x.json': 10 }, fail: new Set() });
  assert.equal(r.ok, 0);
  assert.match(r.why, /^screens\/x\.json over \d+ bytes$/);
  // a file whose bytes stop short of its size (an offset past the stored bytes) is refused the same way
  const s = loadFiles({ ...plain, 'screens/x.json': plain['screens/x.json'] }, { size: { 'screens/x.json': 100000 }, fail: new Set() });
  assert.equal(s.ok, 0);
  assert.equal(s.why, 'screens/x.json over 16384 bytes');
  // size 0 with bytes present
  const z = loadFiles({ ...plain, 'screens/x.json': Buffer.alloc(300000, 0x20) }, { size: { 'screens/x.json': 0 }, fail: new Set() });
  assert.equal(z.ok, 0);
});
