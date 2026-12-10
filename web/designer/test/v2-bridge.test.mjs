// Designer 2.0 stage (a), task 5: the uv2_* bridge in the designer's wasm gives the device loader's verdict, the device
// runner's pixels and the meter, over the same corpus (sim/v2_cases) and goldens (sim/v2_goldens.json) the host tests use.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { loadModule, walk, W, addFile, loadFiles, str, fb, fnv, ids } from './_v2wasm.mjs';

let M;
before(async () => { M = await loadModule(); });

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
      assert.equal(M._uv2_meter_value(4), want.avg, `${name}/${id} avg`);
      assert.ok(M._uv2_meter_value(5) > 0, `${name}/${id} budget avg`);
    }
  }
});

test('second_load_resets: files, theme, screens, render', () => {
  const demo = walk(path.join(ROOT, 'docs/v2/examples/blocks-demo'));
  assert.equal(loadFiles(demo).ok, 1);
  assert.ok(M._uv2_screen_count() > 0);
  assert.ok(fb(0, 0));
  assert.equal(loadFiles({ 'theme.json': Buffer.from('not json') }).ok, 0);   // refused and not drawable: nothing is kept
  assert.equal(M._uv2_drawable(), 0);
  assert.equal(M._uv2_problem_count(), 1);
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

// Draft mode through the JS bridge: every refused case lists its problems, the first is the strict reason, and a
// drawable draft renders every screen. Nothing new is enabled by a draft: ok still means strict accepted.
const toEntries = (files, io) => new Map(Object.entries(files).map(([p, d]) => [p, {
  bytes: io.fail.has(p) ? new Uint8Array(0) : d, size: p in io.size ? io.size[p] : d.length }]));

test('draft_problems_parity: problems[0].reason is the strict reason for every refused case, none when accepted', () => {
  const v2 = createV2(M);
  const names = fs.readdirSync(CASES).filter((n) => n !== 'base' && fs.statSync(path.join(CASES, n)).isDirectory());
  let drawable = 0;
  for (const n of names) {
    const c = buildCase(n);
    if (c.io.fail.size) continue;                       // an unreadable file has no JS-side bytes; the C++ parity test covers it
    const r = v2.load(toEntries(c.files, c.io));
    assert.equal(r.ok, c.expect === 'ok', n);
    if (r.ok) { assert.equal(r.problems.length, 0, n); assert.equal(r.drawable, true, n); continue; }
    assert.ok(r.problems.length >= 1, n);
    assert.equal(r.problems[0].reason, c.expect, n);
    assert.equal(r.why, c.expect, n);
    if (r.drawable) {
      drawable++;
      assert.ok(r.screens.length > 0, n);
      for (let i = 0; i < r.screens.length; i++) {
        const img = v2.render(i, 0);
        assert.ok(img, `${n}: screen ${i} renders`);
        assert.equal(img.width, 480); assert.equal(img.height, 320);
      }
    } else {
      assert.deepEqual(r.screens, [], n);
      assert.equal(v2.render(0, 0), null, n);
    }
  }
  assert.ok(drawable > 10, 'many refused cases still draw');
});

test('draft_json_escape: a reason with quotes parses; the fields are typed', () => {
  const v2 = createV2(M);
  const files = walk(path.join(ROOT, 'ui/v2/builtin'));
  files['screens/menu.json'] = Buffer.from(files['screens/menu.json'].toString().replace('"blocks"', '"colour":1,"blocks"'));
  const r = v2.load(toEntries(files, { size: {}, fail: new Set() }));
  assert.equal(r.ok, false);
  const p = r.problems.find((q) => q.reason.includes('"colour"'));
  assert.ok(p, JSON.stringify(r.problems));
  assert.match(p.reason, /unknown key "colour"/);
  assert.equal(typeof p.file, 'string'); assert.equal(typeof p.screen, 'number');
  assert.equal(typeof p.item, 'number'); assert.equal(typeof p.child, 'number'); assert.equal(typeof p.key, 'string');
  assert.equal(r.more, false);
  assert.equal(r.drawable, true);
  for (let i = 0; i < M._uv2_problem_count(); i++) JSON.parse(str(M._uv2_problem(i)));
  assert.equal(str(M._uv2_problem(999)), '');
});

test('draft_asset_refusal: an art problem is problems[0] and the screens draw with no pictures held', () => {
  const v2 = createV2(M);
  const c = buildCase('art-over-cap');
  const r = v2.load(toEntries(c.files, { size: { 'art/big.art': 196609 }, fail: new Set() }));
  assert.equal(r.ok, false);
  assert.equal(r.problems[0].reason, 'art/big.art over 196608 bytes');
  assert.equal(r.drawable, true);
  assert.ok(v2.render(0, 0));
  assert.equal(v2.load(toEntries(walk(path.join(ROOT, 'ui/v2/builtin')), { size: {}, fail: new Set() })).problems.length, 0);
});

// Stage (c2) task 2: nav edges, reachability, screen modes, mode renders, shown-in-mode and list fields.
const loadDir = (rel, extra = {}) => {
  const v2 = createV2(M);
  const files = { ...walk(path.join(ROOT, rel)), ...extra };
  const r = v2.load(toEntries(files, { size: {}, fail: new Set() }));
  return { v2, r, files };
};
const idx = (r, id) => r.screens.findIndex((s) => s.id === id);

test('nav edges match the blank theme', () => {
  const { v2, r } = loadDir('docs/v2/examples/blank');
  assert.equal(r.ok, true, r.why);
  const n = v2.nav(), id = (i) => r.screens[i].id;
  assert.ok(n.edges.some((e) => id(e.from) === 'scan' && id(e.to) === 'menu' && e.hold === false));
  const fromMenu = new Set(n.edges.filter((e) => id(e.from) === 'menu').map((e) => id(e.to)));
  for (const t of ['codex', 'domain', 'mesh', 'omens', 'echoes', 'attune', 'aspect', 'files']) assert.ok(fromMenu.has(t), t);
  for (const s of ['codex', 'domain']) {
    const e = n.edges.find((x) => id(x.from) === s && id(x.to) === 'detail');
    assert.ok(e, s);
    assert.ok(v2.listFields(idx(r, s), e.block).length > 0, s + ' open-row block is a list');
  }
  assert.equal(n.reachable.length, r.screens.length);
  assert.ok(n.reachable.every((x) => x === true));
});

test('an unlinked screen is unreachable', () => {
  const base = walk(path.join(ROOT, 'docs/v2/examples/blank'));
  const theme = JSON.parse(base['theme.json'].toString());
  theme.screens.push('extra');
  const extra = { 'theme.json': Buffer.from(JSON.stringify(theme)),
    'screens/extra.json': Buffer.from(JSON.stringify({ bg: 'void', blocks: [{ include: 'bar' }] })) };
  const { v2, r } = loadDir('docs/v2/examples/blank', extra);
  assert.equal(r.ok, false);                       // strict load refuses an unreachable screen; the draft still draws
  assert.equal(r.drawable, true);
  const e = idx(r, 'extra'), n = v2.nav();
  assert.equal(n.reachable[e], false);
  assert.ok(!n.edges.some((x) => x.to === e));
});

test('modes: omens lists omens.detail, a plain screen none', () => {
  const { v2, r } = loadDir('ui/v2/builtin');
  assert.ok(v2.modes(idx(r, 'omens')).includes('omens.detail'));
  assert.deepEqual(v2.modes(idx(r, 'scan')), ['scan.alert', 'scan.alert.low', 'scan.alert.med', 'scan.alert.high']);   // alerts-v2
  assert.deepEqual(v2.modes(999), []);
});

test('renderMode: a mode changes the picture, "" is the sample, a foreign mode is null', () => {
  const { v2, r } = loadDir('ui/v2/builtin');
  const o = idx(r, 'omens');
  const a = v2.render(o, 0), b = v2.renderMode(o, 0, 'omens.detail'), c = v2.renderMode(o, 0, '');
  assert.ok(b);
  assert.ok(a.data.some((v, k) => v !== b.data[k]), 'omens.detail differs');
  assert.deepEqual(Array.from(c.data), Array.from(a.data));
  assert.equal(v2.renderMode(o, 0, 'files.confirm'), null);
  assert.equal(v2.renderMode(o, 0, 'nonsense'), null);
});

test('shown: an omens.detail block is hidden without the mode, shown with it', () => {
  const { v2, r } = loadDir('ui/v2/builtin');
  const o = idx(r, 'omens'), src = JSON.parse(fs.readFileSync(path.join(ROOT, 'ui/v2/builtin/screens/omens.json'), 'utf8'));
  const flat = v2.blocks(o);
  const k = flat.findIndex((b, i) => b.item >= 0 && b.child < 0 && src.blocks[b.item].when === 'omens.detail');
  assert.ok(k >= 0);
  assert.equal(v2.shown(o, 0, '')[k], false);
  assert.equal(v2.shown(o, 0, 'omens.detail')[k], true);
  assert.equal(v2.shown(o, 0, 'files.confirm').length, 0);
});

test('listFields: the codex list names the Codex fields; a non-list block has none', () => {
  const { v2, r } = loadDir('docs/v2/examples/blank');
  const c = idx(r, 'codex'), bl = v2.blocks(c);
  const li = bl.findIndex((b) => b.h >= 200);
  assert.deepEqual(v2.listFields(c, li), ['name', 'hidden', 'chan', 'rssi', 'band', 'threat']);
  assert.deepEqual(v2.listFields(c, 0), []);
  assert.deepEqual(v2.listFields(c, 9999), []);
});

// ---- alerts-v2, task 7: the fire-alert control and the alert meter ----
function builtinFiles() { return new Map(Object.entries(walk(path.join(ROOT, 'ui/v2/builtin'))).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }])); }
test('fire_alert_high: the wasm try turns scan.alert.high on and off', () => {
  const v2 = createV2(M), info = v2.load(builtinFiles());
  const scan = info.screens.findIndex((s) => s.id === 'scan');
  const shown = v2.shown(scan, 0, 'scan.alert.high'), blocks = v2.blocks(scan);
  const hi = blocks.findIndex((b) => b.w === 480 && b.h === 320);
  assert.ok(hi >= 0 && shown[hi] === true, 'the full-screen alert block shows under scan.alert.high');
  const t = v2.tryit;
  assert.equal(t.begin(0), true);
  assert.equal(t.screen(), scan);
  t.step(1000, false, -1, -1);
  const calm = Array.from(t.frame());
  assert.equal(typeof t.alert, 'function');
  assert.equal(t.alert(2, 1100), true);
  t.step(3000, false, -1, -1);
  const high = Array.from(t.frame());
  assert.notDeepEqual(high, calm, 'the HIGH alert replaces the screen');
  const full = Array.from(v2.renderMode(scan, 0, 'scan.alert.high').data.filter((_, i) => i % 4 === 0));   // red bytes of the forced render
  assert.equal(high[0] === calm[0] && high[100] === calm[100] && high[479] === calm[479], false);
  assert.equal(t.alert(-1, 3100), true);
  t.step(3200, false, -1, -1);
  assert.notDeepEqual(Array.from(t.frame()), high, 'off puts the scan back');
  assert.equal(t.alert(3, 0), false); assert.equal(t.alert(-2, 0), false);
  t.end();
  assert.equal(t.alert(1, 0), false, 'no try runs');
  assert.ok(full.length > 0);
});
test('alert_meter: per level, worst of them, null where it does not apply', () => {
  const v2 = createV2(M), info = v2.load(builtinFiles());
  const scan = info.screens.findIndex((s) => s.id === 'scan'), menu = info.screens.findIndex((s) => s.id === 'menu');
  const a = v2.alertMeter(scan, 0);
  assert.ok(a && a.low > 0 && a.med > 0 && a.high > 0);
  assert.equal(a.worst, Math.max(a.low, a.med, a.high));
  const m = v2.meter(scan, 0);
  assert.ok(a.worst >= m.avg, 'an alert frame costs at least the calm one');
  assert.equal(v2.alertMeter(menu, 0), null, 'not a Scan screen');
  assert.equal(v2.alertMeter(99, 0), null);
});

// ---- alerts layer 2, Task 10: the Fire alert timeline (uv2_render_alert, uv2_alert_timing, uv2_try_dismiss) and the line minimum ----
import { buildVideo, PAL_BYTES } from '../js/radarvideo.js';
const SENTINEL = 0x3A1C;                             // RGB565 a palette and the sample scene never use: the video's every pixel
// The alert-video example with its HIGH video (240x160, the full-screen block halved) made all SENTINEL by buildVideo.
function sentinelExample() {
  const m = new Map(Object.entries(walk(path.join(ROOT, 'docs/v2/examples/alert-video'))).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
  const pal = new Uint8Array(PAL_BYTES);
  for (let i = 0; i < 16; i++) { pal[2 * i] = SENTINEL & 255; pal[2 * i + 1] = SENTINEL >> 8; }
  const frames = Array.from({ length: 6 }, (_, f) => Uint8Array.from({ length: 240 * 160 }, (_, i) => (i + f) & 15));
  const vid = buildVideo(frames, pal, 240, 160);
  m.set('video/full.vid', { bytes: vid, size: vid.length });
  return m;
}
const sentinels = (img) => { let n = 0; for (let i = 0; i < img.data.length; i += 4) n += img.data[i] === (((SENTINEL >> 11) & 31) << 3 | ((SENTINEL >> 11) & 31) >> 2) && img.data[i + 1] === (((SENTINEL >> 5) & 63) << 2 | ((SENTINEL >> 5) & 63) >> 4) && img.data[i + 2] === ((SENTINEL & 31) << 3 | (SENTINEL & 31) >> 2); return n; };
const same = (a, b) => Buffer.compare(Buffer.from(a.data), Buffer.from(b.data)) === 0;

test('render_alert: a video block plays its in from black, its video in the hold, its out after the dismiss', () => {
  const v2 = createV2(M), info = v2.load(sentinelExample());
  assert.equal(info.ok, true, info.why);
  const scan = info.screens.findIndex((s) => s.id === 'scan');
  const t = v2.alertTiming(scan, 2);
  assert.deepEqual(t, { inMs: 1500, outMs: 1000 }, 'HIGH: bleed in 1500, gibson out 1000, from the loader');
  const in0 = v2.renderAlert(scan, 0, 2, 0, -1), hold = v2.renderAlert(scan, 0, 2, t.inMs + 100, -1), calm = v2.renderMode(scan, 0, '');
  assert.ok(in0 && hold && calm);
  assert.equal(sentinels(in0), 0, 'the in at ms 0: no video pixel yet');
  assert.equal(sentinels(calm), 0, 'the sentinel colour is not in the calm screen');
  const h = sentinels(hold);
  assert.ok(h > 480 * 320 / 2, `the hold at in_ms + 100 shows the video (${h} px)`);
  const outAt = t.inMs + 2000;
  const mid = v2.renderAlert(scan, 0, 2, outAt + t.outMs / 2, outAt), still = v2.renderAlert(scan, 0, 2, outAt + t.outMs / 2, -1);
  assert.equal(same(mid, still), false, 'dismissed at outAt, the frame is the out, not the hold');
  assert.ok(sentinels(mid) < sentinels(still), 'the out hides part of the video');
  const after = v2.renderAlert(scan, 0, 2, outAt + t.outMs + 50, outAt);
  assert.equal(sentinels(after), 0, 'after the out the video is gone');
  assert.equal(same(after, v2.renderMode(scan, 0, '')), true, 'after the out: the screen without the alert');
  assert.equal(v2.renderAlert(scan, 0, 3, 0, -1), null, 'a bad level');
  assert.equal(v2.renderAlert(99, 0, 2, 0, -1), null, 'a bad screen');
});

test('alert_timing: the shown video block\'s lengths per level (cut is 0); null with no video block', () => {
  const v2 = createV2(M);
  let info = v2.load(sentinelExample());
  const scan = info.screens.findIndex((s) => s.id === 'scan'), menu = info.screens.findIndex((s) => s.id === 'menu');
  assert.deepEqual(v2.alertTiming(scan, 0), { inMs: 0, outMs: 0 }, 'LOW: a video, cut in and out');
  assert.deepEqual(v2.alertTiming(scan, 1), { inMs: 1200, outMs: 800 });
  assert.equal(v2.alertTiming(menu, 2), null);
  info = v2.load(builtinFiles());
  assert.equal(v2.alertTiming(info.screens.findIndex((s) => s.id === 'scan'), 2), null, 'the built-in: rites, nothing to time');
});

test('line_min: the loader\'s minimum for a placed line (the refusal names the same size)', () => {
  const v2 = createV2(M), m = sentinelExample();
  const scanP = 'screens/scan.json', scan = JSON.parse(new TextDecoder().decode(m.get(scanP).bytes));
  const hi = scan.blocks.find((b) => b.type === 'alert' && b.when === 'scan.alert.high');
  hi.words = { eye: { rect: [224, 20, 32, 32] }, name: { rect: [40, 200, 10, 10] }, why: { rect: [40, 240, 400, 16] }, device: { rect: [40, 286, 400, 14] }, conf: { rect: [40, 262, 400, 20] } };
  const b = new TextEncoder().encode(JSON.stringify(scan));
  m.set(scanP, { bytes: b, size: b.length });
  const r = v2.load(m);
  assert.equal(r.ok, false);
  const want = /words name too small \(min (\d+)x(\d+)\)/.exec(r.why);
  assert.ok(want, r.why);
  assert.deepEqual(v2.lineMin('name', -1), { w: +want[1], h: +want[2] });
  for (const l of ['eye', 'name', 'why', 'device', 'conf']) { const x = v2.lineMin(l, -1); assert.ok(x.w > 0 && x.h > 0, l); }
  assert.equal(v2.lineMin('nope', -1), null);
  assert.equal(v2.lineMin('name', 0), null, 'no font 0 loaded');
});

test('try_dismiss: the fired alert goes as a tap takes it, the out plays, then the calm screen', () => {
  const v2 = createV2(M), info = v2.load(sentinelExample());
  const scan = info.screens.findIndex((s) => s.id === 'scan'), t = v2.tryit;
  assert.equal(t.begin(0), true);
  assert.equal(t.screen(), scan);
  assert.equal(t.dismiss(900), 'none', 'no alert up: nothing');
  t.step(1000, false, -1, -1);
  const calm = t.frame();
  assert.equal(t.alert(2, 1000), true);
  for (let ms = 40; ms <= 3500; ms += 40) t.step(1000 + ms, false, -1, -1);
  assert.equal(t.alertOn(), true);
  t.dismiss(4500);
  assert.equal(t.alertOn(), false);
  t.step(5000, false, -1, -1);
  assert.notDeepEqual(t.frame(), calm, 'mid out: not the calm screen');
  t.step(5600, false, -1, -1);
  assert.deepEqual(t.frame(), calm, 'after the out: the calm screen');
  t.end();
  assert.equal(t.dismiss(6000), 'none', 'no try runs');
});
