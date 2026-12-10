// Designer 2.0 stage (d), task 6: install a format-2 theme over USB (Web Serial) and select it with /themes/v2.txt.
// The serial run is driven against the fake device (_fakedevice.mjs); no real port is ever opened here.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { read } from './_util.mjs';
import { FakeDevice } from './_fakedevice.mjs';
import { Cancelled, putSteps, parseReply, Session } from '../js/usbinstall.js';
import { isAllowedV2, planV2Install, installV2, canInstall, installGate, installFailNote, totalMsFor, defaultFolder, parseReplyV2 } from '../v2/js/v2install.js';

const FAST = { settle: 40, boot: 600, probe: 300, put: 400, chunk: 150, end: 400, abort: 150 };
const bytes = (n, seed) => Uint8Array.from({ length: n }, (_, i) => (i * 37 + seed) & 255);
const ent = (b) => ({ bytes: b, size: b.length });
// A theme with 2 screens, 1 set, 1 picture (insertion order deliberately not the send order).
const THEME = () => new Map([
  ['theme.json', ent(bytes(300, 1))],
  ['art/p.art', ent(bytes(500, 2))],
  ['screens/b.json', ent(bytes(200, 3))],
  ['sets/s.json', ent(bytes(150, 4))],
  ['screens/a.json', ent(bytes(250, 5))],
]);
const sent = (dev) => dev.received.filter((l) => l !== '');

// ------------------------------------------------------------- allow list
test('allow_list', () => {
  const ok = [
    '', 'SDLS /themes', 'END', 'ABORT', 'D 0 616263', 'D 9727 ' + 'ab'.repeat(96),
    'SDPUT /themes/my-theme/theme.json 300 0123abcd',
    'SDPUT /themes/My_Theme/screens/a.json 1 0123abcd',
    'SDPUT /themes/x/screens/' + 'a'.repeat(15) + '.json 1 0123abcd',
    'SDPUT /themes/x/sets/s_1.json 16384 0123abcd',
    'SDPUT /themes/x/art/p-1_x.art 196608 0123abcd',
    'SDPUT /themes/x/art/' + 'n'.repeat(19) + '.art 5 0123abcd',
    'SDPUT /themes/x/fonts/big-font.fnt 12800 0123abcd',
    'SDPUT /themes/v2.txt 9 0123abcd',
  ];
  for (const l of ok) assert.ok(isAllowedV2(l), l);
  const bad = [
    'SDDEL /themes/x/theme.json', 'SDDEL /themes/v2.txt', 'SDRMDIR x', 'REBOOT', 'SDCAT /diag.log', 'SDLS', 'SDLS /', 'SDLS /themes/x',
    'SDPUT /themes/x/layout.json 3 352441c2', 'SDPUT /themes/x/emblem.bin 3 352441c2', 'SDPUT /themes/x/radar.vid 3 352441c2',
    'SDPUT /themes/x/a0.art 3 352441c2', 'SDPUT /themes/x/f0.fnt 3 352441c2',
    'SDPUT /themes/../screens/a.json 3 352441c2', 'SDPUT /themes/x/screens/../a.json 3 352441c2', 'SDPUT /themes/x/../v2.txt 3 352441c2',
    'SDPUT /themes/x/screens/A.json 3 352441c2', 'SDPUT /themes/x/sets/Set.json 3 352441c2', 'SDPUT /themes/x/art/P.art 3 352441c2',
    'SDPUT /themes/x/screens/' + 'a'.repeat(16) + '.json 3 352441c2', 'SDPUT /themes/x/art/' + 'n'.repeat(20) + '.art 3 352441c2',
    'SDPUT /themes/x/screens/a-b.json 3 352441c2', 'SDPUT /themes/x/screens/con.json 3 352441c2', 'SDPUT /themes/x/art/nul.art 3 352441c2',
    'SDPUT /themes/CON/theme.json 3 352441c2', 'SDPUT /themes/com1/screens/a.json 3 352441c2',
    'SDPUT /themes/' + 'x'.repeat(32) + '/theme.json 3 352441c2', 'SDPUT /themes/x.y/theme.json 3 352441c2',
    'SDPUT /themes/x/theme.json 0 352441c2', 'SDPUT /themes/x/theme.json 3 352441C2', 'SDPUT /themes/x/theme.json 3 352441c2 x',
    'SDPUT /themes/V2.TXT 3 352441c2', 'SDPUT /themes/v2.txt.tmp 3 352441c2', 'SDPUT /themes/x/v2.txt 3 352441c2',
    'SDPUT /themes/x/screens/a.json.tmp 3 352441c2', 'SDPUT /diag.log 3 352441c2',
    'D 0 6162630', 'D 0 ' + 'ab'.repeat(97), 'END x', 'ABORT\nREBOOT', 'end', 'TEST', 'NETRESET',
  ];
  for (const l of bad) assert.ok(!isAllowedV2(l), JSON.stringify(l));
  // A line of 201 characters is refused even when its shape is right; 200 is the device's cap.
  const long = 'D 780288 ' + 'ab'.repeat(96), fits = 'D 78028 ' + 'ab'.repeat(96);
  assert.equal(long.length, 201); assert.equal(fits.length, 200);
  assert.ok(!isAllowedV2(long)); assert.ok(isAllowedV2(fits));
  assert.ok(!isAllowedV2(null) && !isAllowedV2(undefined) && !isAllowedV2(42));
});

test('the module source never contains a destructive command as a string to send', () => {
  const src = read('web/designer/v2/js/v2install.js').split('\n').filter((l) => !/^\s*\/\//.test(l)).join('\n');
  for (const w of ["'SDDEL", "'SDRMDIR", "'REBOOT", '"SDDEL', '"REBOOT', '`SDDEL', '`REBOOT', '`SDRMDIR', '"SDRMDIR']) assert.ok(!src.includes(w), w);
});

test('a refused command is never written, whatever asks for it', async () => {
  const dev = new FakeDevice();
  const s = new Session(dev.port(), {}, { allow: isAllowedV2, parse: parseReplyV2 });
  for (const l of ['REBOOT', 'SDDEL /themes/v2.txt', 'SDPUT /themes/x/layout.json 3 352441c2']) await assert.rejects(s.send(l), /refusing/);
  assert.equal(dev.writes, 0);
});

test('parseReplyV2 takes OK put for format-2 paths and v2.txt; v1 parseReply still does not', () => {
  for (const p of ['/themes/Demo/screens/a.json', '/themes/demo/fonts/f-1.fnt', '/themes/v2.txt', '/themes/demo/theme.json']) {
    assert.deepEqual(parseReplyV2('OK put ' + p + ' 12'), { kind: 'put', path: p, size: 12 }, p);
  }
  assert.equal(parseReply('OK put /themes/demo/screens/a.json 12'), null);
  assert.equal(parseReply('OK put /themes/v2.txt 5'), null);
  for (const l of ['OK put /themes/con/theme.json 3', 'OK put /themes/demo/screens/con.json 3', 'OK put /themes/demo/emblem.bin 3', 'OK put /themes/x/../v2.txt 3']) assert.equal(parseReplyV2(l), null, l);
  assert.deepEqual(parseReplyV2('DONE 5 0123abcd'), { kind: 'done', size: 5, crc: '0123abcd' });
});

// ------------------------------------------------------------- the plan
test('plan_order', () => {
  const p = planV2Install('demo', THEME());
  assert.deepEqual(p.steps.map((s) => s.path), [
    '/themes/demo/screens/a.json', '/themes/demo/screens/b.json', '/themes/demo/sets/s.json', '/themes/demo/art/p.art',
    '/themes/demo/theme.json', '/themes/v2.txt',
  ]);
  assert.deepEqual([...p.steps[5].bytes], [...new TextEncoder().encode('demo\n')]);
  assert.deepEqual(p.deadlineMs, p.steps.map((s) => totalMsFor(s.bytes.length) - 2000));
  assert.equal(p.totalMs, p.deadlineMs.reduce((a, b) => a + b, 0));
  // sdcmd.h totalMsFor: 120 s up to 9728 bytes, then 300 ms per KiB on top.
  assert.equal(totalMsFor(9728), 120000);
  assert.equal(totalMsFor(9729), 120000 + 9 * 300);
  assert.equal(totalMsFor(196608), 120000 + 192 * 300);
  // Every line the plan would send passes the allow list.
  for (const s of p.steps) for (const st of putSteps(s.path, s.bytes)) assert.ok(isAllowedV2(st.line), st.line);
});

test('plan: fonts after art, each subfolder sorted', () => {
  const m = THEME(); m.set('fonts/z.fnt', ent(bytes(10, 1))); m.set('fonts/b.fnt', ent(bytes(10, 2))); m.set('art/a.art', ent(bytes(10, 3)));
  const p = planV2Install('demo', m).steps.map((s) => s.path.slice('/themes/demo/'.length));
  assert.deepEqual(p.slice(3, 7), ['art/a.art', 'art/p.art', 'fonts/b.fnt', 'fonts/z.fnt']);
});

// 2.0 alerts, layer 2: video/<name>.vid (sdcmd K_V2VIDEO, at most v2lim::MAX_VIDEO_TOTAL bytes) installs with the other
// subfolders, before theme.json (which names it), each sorted.
test('plan: videos after fonts, before theme.json; the device\'s size cap; the allow list takes video/<name>.vid', () => {
  const m = THEME(); m.set('video/z.vid', ent(bytes(40, 1))); m.set('video/card.vid', ent(bytes(30, 2))); m.set('fonts/f.fnt', ent(bytes(10, 3)));
  assert.deepEqual(planV2Install('demo', m).steps.map((s) => s.path), ['screens/a.json', 'screens/b.json', 'sets/s.json', 'art/p.art', 'fonts/f.fnt',
    'video/card.vid', 'video/z.vid', 'theme.json'].map((x) => '/themes/demo/' + x).concat(['/themes/v2.txt']));
  for (const st of planV2Install('demo', m).steps) for (const x of putSteps(st.path, st.bytes)) assert.ok(isAllowedV2(x.line), x.line);
  assert.ok(isAllowedV2('SDPUT /themes/x/video/' + 'n'.repeat(19) + '.vid 2097152 0123abcd'));
  for (const bad of ['SDPUT /themes/x/video/' + 'n'.repeat(20) + '.vid 3 0123abcd', 'SDPUT /themes/x/video/V.vid 3 0123abcd', 'SDPUT /themes/x/video/a.art 3 0123abcd', 'SDPUT /themes/x/video/nul.vid 3 0123abcd'])
    assert.equal(isAllowedV2(bad), false, bad);
  const big = THEME(); big.set('video/v.vid', ent(new Uint8Array(2097153)));
  assert.throws(() => planV2Install('demo', big), /video\/v\.vid.*2097152/);
  const ok = THEME(); ok.set('video/v.vid', ent(new Uint8Array(2097152).fill(1)));
  assert.doesNotThrow(() => planV2Install('demo', ok));
  for (const p2 of ['video/x.mp4', 'video/a/b.vid', 'videos/x.vid']) { const m2 = THEME(); m2.set(p2, ent(bytes(5, 1))); assert.throws(() => planV2Install('demo', m2), /is not a file/, p2); }
});

test('plan refuses a bad folder, a path outside format 2, a missing theme.json, a cut or oversize file', () => {
  for (const f of ['CON', 'nul', '', 'a.b', 'a/b', '..', 'x'.repeat(32), null]) assert.throws(() => planV2Install(f, THEME()), /folder/i, String(f));
  for (const p of ['layout.json', 'emblem.bin', 'screens/A.json', 'art/x.png', 'art/../x.art', 'screens/sub/a.json', 'v2.txt', '../v2.txt', 'readme.txt']) {
    const m = THEME(); m.set(p, ent(bytes(5, 1)));
    assert.throws(() => planV2Install('demo', m), new RegExp(p.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')), p);
  }
  const noManifest = THEME(); noManifest.delete('theme.json');
  assert.throws(() => planV2Install('demo', noManifest), /theme\.json/);
  const cut = THEME(); cut.set('art/p.art', { bytes: bytes(10, 1), size: 20 });
  assert.throws(() => planV2Install('demo', cut), /art\/p\.art/);
  const big = THEME(); big.set('screens/a.json', ent(new Uint8Array(16385)));
  assert.throws(() => planV2Install('demo', big), /screens\/a\.json.*16384/);
  const empty = THEME(); empty.set('sets/s.json', ent(new Uint8Array(0)));
  assert.throws(() => planV2Install('demo', empty), /sets\/s\.json/);
});

test('defaultFolder: from the theme name, lower case, cut to what folderOk takes', () => {
  assert.equal(defaultFolder('Blocks Demo!'), 'blocks-demo');
  assert.equal(defaultFolder('  '), 'theme');
  assert.equal(defaultFolder('con'), 'con-theme');
  assert.equal(defaultFolder('A'.repeat(40)), 'a'.repeat(31));
});

// ------------------------------------------------------------- the serial run
test('installs_and_selects', async () => {
  const dev = new FakeDevice({ banner: true, statusEvery: 3, split: 7 });
  const files = THEME();
  const prog = [];
  const r = await installV2(dev.port(), files, { folder: 'demo', timeouts: FAST, onProgress: (p) => prog.push(p) });
  assert.deepEqual(r, { folder: 'demo' });
  for (const [p, e] of files) assert.deepEqual([...dev.get('/themes/demo/' + p)], [...e.bytes], p);
  assert.equal(new TextDecoder().decode(dev.get('/themes/v2.txt')), 'demo\n');
  const last = prog[prog.length - 1];
  assert.equal(last.phase, 'done');
  assert.equal(last.n, 6); assert.equal(last.of, 6);
  assert.equal(last.sent, last.total);
  assert.ok(prog.some((p) => p.phase === 'upload' && p.n === 1 && p.file === '/themes/demo/screens/a.json'));
  assert.equal(dev.up, null);
});

test('asks_before_overwrite', async () => {
  const dev = new FakeDevice({ dirs: ['/themes/Demo'] });
  const asked = [];
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST, decide: async (q) => { asked.push(q); return false; } }), Cancelled);
  assert.equal(asked.length, 1);
  assert.equal(asked[0].folder, 'Demo', 'FAT matches folder names in any case');
  assert.ok(!sent(dev).some((l) => l.startsWith('SDPUT')), 'declining sends no SDPUT');
  // Agreeing installs over it.
  const dev2 = new FakeDevice({ dirs: ['/themes/demo'] });
  const r = await installV2(dev2.port(), THEME(), { folder: 'demo', timeouts: FAST, decide: async () => true });
  assert.equal(r.folder, 'demo');
  assert.equal(new TextDecoder().decode(dev2.get('/themes/v2.txt')), 'demo\n');
  // No decide at all with a collision: refused, nothing written.
  const dev3 = new FakeDevice({ dirs: ['/themes/demo'] });
  await assert.rejects(installV2(dev3.port(), THEME(), { folder: 'demo', timeouts: FAST }), /already on the card/);
  assert.ok(!sent(dev3).some((l) => l.startsWith('SDPUT')));
});

test('no_select_after_failure', async () => {
  // Every D line of the 2nd file comes back "ERR past declared size": the chunk is retried, then the install stops.
  const dev = new FakeDevice({ corrupt: (target, off, d) => (target.endsWith('/screens/b.json') ? [...d, ...new Array(300).fill(0)] : d) });
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST }), (e) => {
    assert.match(e.message, /\/themes\/demo\/screens\/b\.json/);
    assert.match(e.message, /past declared size/);
    return true;
  });
  const cmds = sent(dev);
  assert.equal(cmds.filter((l) => l.startsWith('D 0 ')).length, 1 + 4, 'the first file once, the failing one 1 + 3 retries');
  assert.equal(cmds[cmds.length - 1], 'ABORT');
  assert.ok(!cmds.some((l) => l.startsWith('SDPUT /themes/v2.txt')), 'v2.txt never written');
  assert.equal(dev.get('/themes/v2.txt'), undefined);
  assert.ok(dev.get('/themes/demo/screens/a.json'), 'the first file landed');
  assert.equal(dev.up, null);
});

test('cancel_mid_file', async () => {
  const dev = new FakeDevice();
  const ac = new AbortController();
  const big = THEME(); big.set('art/p.art', ent(bytes(2000, 7)));
  await assert.rejects(installV2(dev.port(), big, {
    folder: 'demo', timeouts: FAST, signal: ac.signal,
    onProgress: (p) => { if (p.file === '/themes/demo/art/p.art' && p.fileSent >= 480) ac.abort(); },
  }), Cancelled);
  const cmds = sent(dev);
  assert.equal(cmds[cmds.length - 1], 'ABORT');
  assert.ok(!cmds.some((l) => l.startsWith('SDPUT /themes/v2.txt')));
  assert.ok(!cmds.some((l) => l.startsWith('SDPUT /themes/demo/theme.json')));
  assert.equal(dev.get('/themes/v2.txt'), undefined);
  assert.equal(dev.up, null);
});

test('cancelled before it starts: nothing at all is sent', async () => {
  const dev = new FakeDevice();
  const ac = new AbortController(); ac.abort();
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST, signal: ac.signal }), Cancelled);
  assert.deepEqual(dev.received, []);
});

test('a bad plan is refused before the port is touched', async () => {
  const dev = new FakeDevice();
  const m = THEME(); m.set('layout.json', ent(bytes(5, 1)));
  await assert.rejects(installV2(dev.port(), m, { folder: 'demo', timeouts: FAST }), /layout\.json/);
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'CON', timeouts: FAST }), /folder/i);
  assert.equal(dev.writes, 0); assert.equal(dev.reads, 0);
});

test('a lost OK: the chunk is resent and the install completes', async () => {
  const dev = new FakeDevice({ dropOk: [2] });
  const r = await installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST });
  assert.equal(r.folder, 'demo');
  assert.equal(new TextDecoder().decode(dev.get('/themes/v2.txt')), 'demo\n');
});

test('a device that goes silent: bounded, ABORT, no v2.txt', async () => {
  const dev = new FakeDevice({ silentAfter: 4 });
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST }), /\/themes\/demo\//);
  const cmds = sent(dev);
  assert.equal(cmds[cmds.length - 1], 'ABORT');
  assert.ok(!cmds.some((l) => l.startsWith('SDPUT /themes/v2.txt')));
});

test('only_allowed_lines', async () => {
  const dev = new FakeDevice({ banner: true, dropOk: [3], dirs: ['/themes/demo'] });
  await installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST, decide: () => true });
  const dev2 = new FakeDevice({ corrupt: (t, o, d) => (t.endsWith('sets/s.json') ? [...d, 1] : d) });
  await assert.rejects(installV2(dev2.port(), THEME(), { folder: 'demo', timeouts: FAST }));
  for (const d of [dev, dev2]) {
    assert.ok(d.received.length > 10);
    for (const l of d.received) assert.ok(isAllowedV2(l), JSON.stringify(l));
  }
});

// ------------------------------------------------------------- the page gate
test('refuses_not_ok', () => {
  const ok = { ok: true, drawable: true, problems: [] };
  const draft = { ok: false, drawable: true, problems: [{ reason: 'x' }] };
  assert.equal(canInstall(ok, true), true);
  assert.equal(canInstall(ok, true, ['green', 'amber']), true);
  assert.equal(canInstall(draft, true), false, 'a draft-only result');
  assert.equal(canInstall(ok, false), false, 'no Web Serial');
  assert.equal(canInstall(ok, true, ['green', 'red']), false, 'a screen too slow, as Download');
  assert.equal(canInstall(null, true), false);
});

// ------------------------------------------------------------- final review fixes
test('gate_refuses_what_the_plan_refuses', () => {
  const ok = { ok: true, drawable: true, problems: [] };
  assert.equal(canInstall(ok, true, [], THEME()), true);
  const stray = THEME(); stray.set('notes.txt', ent(bytes(10, 9)));
  assert.equal(canInstall(ok, true, [], stray), false, 'a file outside the format-2 set');
  const g = installGate(ok, true, [], stray);
  assert.equal(g.ok, false);
  assert.match(g.reason, /notes\.txt/);
  assert.equal(installGate(ok, true, [], THEME()).reason, '');
  assert.equal(installGate(ok, false, [], THEME()).ok, false);
});

test('failed_overwrite_note', () => {
  const plain = installFailNote(new Error('x: timed out'), { existed: false, started: true });
  assert.match(plain, /Not installed: x: timed out/);
  assert.match(plain, /not selected/);
  const mixed = installFailNote(Object.assign(new Error('boom'), { existed: true, started: true }), { folder: 'demo' });
  assert.match(mixed, /\/themes\/demo/);
  assert.match(mixed, /old selection|already selects|may be mixed/i);
  assert.match(mixed, /install again/i);
  assert.doesNotMatch(mixed, /was not selected/);
  const early = installFailNote(Object.assign(new Error('boom'), { existed: true, started: false }), { folder: 'demo' });
  assert.match(early, /not selected/, 'nothing was written, so nothing is mixed');
});

test('install_error_says_what_was_written', async () => {
  const dev = new FakeDevice({ dirs: ['/themes/demo'], corrupt: (target, off, d) => (target.endsWith('/screens/b.json') ? [...d, ...new Array(300).fill(0)] : d) });
  await assert.rejects(installV2(dev.port(), THEME(), { folder: 'demo', timeouts: FAST, decide: () => true }), (e) => {
    assert.equal(e.existed, true); assert.equal(e.started, true); return true;
  });
});
