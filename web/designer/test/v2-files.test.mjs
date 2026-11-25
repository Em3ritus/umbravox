// Designer 2.0 viewer: files.js (no DOM): which files of a folder or zip are a theme, and the zip reader's bounds.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import zlib from 'node:zlib';
import { makeZip } from '../js/zip.js';
import { themeFiles, readZip, CAP } from '../v2/js/files.js';

const E = (o) => new Map(Object.entries(o).map(([k, v]) => [k, { bytes: Buffer.from(v), size: Buffer.byteLength(v) }]));

test('a theme nested one level down is found, paths made relative', () => {
  const { files, ignored } = themeFiles(E({ 'mytheme/theme.json': '{}', 'mytheme/screens/scan.json': '{}', 'mytheme/sets/bars.json': '{}' }));
  assert.deepEqual([...files.keys()].sort(), ['screens/scan.json', 'sets/bars.json', 'theme.json']);
  assert.deepEqual(ignored, []);
});

test('.DS_Store and README.md are ignored and listed', () => {
  const { files, ignored } = themeFiles(E({ 'theme.json': '{}', '.DS_Store': 'x', 'README.md': 'x', 'art/a.bin': 'x', 'fonts/f.fnt': 'x', 'screens/a/b.json': 'x' }));
  assert.deepEqual([...files.keys()].sort(), ['art/a.bin', 'fonts/f.fnt', 'theme.json']);
  assert.deepEqual(ignored.sort(), ['.DS_Store', 'README.md', 'screens/a/b.json']);
});

test('a 50 MB entry keeps its size but only 262144 bytes', () => {
  const m = new Map([['theme.json', { bytes: Buffer.alloc(CAP + 5, 1), size: 52428800 }]]);
  const { files } = themeFiles(m);
  assert.equal(files.get('theme.json').size, 52428800);
  assert.equal(files.get('theme.json').bytes.length, 262144);
});

test('several theme.json: the shallowest wins, the others are ignored', () => {
  const { files, ignored } = themeFiles(E({ 'a/theme.json': '{"a":1}', 'theme.json': '{"r":1}', 'b/theme.json': '{}', 'screens/x.json': '{}', 'a/screens/y.json': '{}' }));
  assert.equal(Buffer.from(files.get('theme.json').bytes).toString(), '{"r":1}');
  assert.deepEqual([...files.keys()].sort(), ['screens/x.json', 'theme.json']);
  assert.deepEqual(ignored.sort(), ['a/screens/y.json', 'a/theme.json', 'b/theme.json']);
});

test('no theme.json: nothing kept, everything ignored', () => {
  const { files, ignored } = themeFiles(E({ 'x/y.json': '{}' }));
  assert.equal(files.size, 0);
  assert.deepEqual(ignored, ['x/y.json']);
});

test('readZip reads stored and deflated entries', async () => {
  const stored = makeZip([{ path: 'p/theme.json', data: Buffer.from('{"s":1}') }]);
  const r = await readZip(stored);
  assert.equal(Buffer.from(r.entries.get('p/theme.json').bytes).toString(), '{"s":1}');
  assert.equal(r.entries.get('p/theme.json').size, 7);
});

// a one-entry deflate zip by hand (central directory carries the sizes)
function deflZip(name, raw, declared = raw.length, method = 8, body = zlib.deflateRawSync(raw)) {
  const nm = Buffer.from(name);
  const lh = Buffer.alloc(30); lh.writeUInt32LE(0x04034b50, 0); lh.writeUInt16LE(20, 4); lh.writeUInt16LE(method, 8);
  lh.writeUInt32LE(body.length, 18); lh.writeUInt32LE(declared, 22); lh.writeUInt16LE(nm.length, 26);
  const cd = Buffer.alloc(46); cd.writeUInt32LE(0x02014b50, 0); cd.writeUInt16LE(20, 4); cd.writeUInt16LE(20, 6); cd.writeUInt16LE(method, 10);
  cd.writeUInt32LE(body.length, 20); cd.writeUInt32LE(declared, 24); cd.writeUInt16LE(nm.length, 28);
  const off = 0, cdOff = 30 + nm.length + body.length;
  const eo = Buffer.alloc(22); eo.writeUInt32LE(0x06054b50, 0); eo.writeUInt16LE(1, 8); eo.writeUInt16LE(1, 10);
  eo.writeUInt32LE(46 + nm.length, 12); eo.writeUInt32LE(cdOff, 16);
  return new Uint8Array(Buffer.concat([lh, nm, body, cd, nm, eo]));
}

test('deflate entry inflates', async () => {
  const r = await readZip(deflZip('theme.json', Buffer.from('{"d":2}')));
  assert.equal(Buffer.from(r.entries.get('theme.json').bytes).toString(), '{"d":2}');
});

test('a zip bomb stops at the cap and keeps a size above it', async () => {
  const raw = Buffer.alloc(64 * 1024 * 1024, 0);
  const r = await readZip(deflZip('theme.json', raw, 5));        // the header lies about the size
  const e = r.entries.get('theme.json');
  assert.equal(e.bytes.length, CAP);
  assert.ok(e.size > CAP);
});

test('unsupported method and unsafe paths are ignored with a reason, not thrown', async () => {
  const a = await readZip(deflZip('theme.json', Buffer.from('x'), 1, 12, Buffer.from('x')));
  assert.equal(a.entries.size, 0);
  assert.match(a.ignored[0], /theme\.json.*method/);
  for (const bad of ['../evil.json', '/abs.json', 'a/../../b.json']) {
    const r = await readZip(deflZip(bad, Buffer.from('x')));
    assert.equal(r.entries.size, 0, bad);
    assert.equal(r.ignored.length, 1, bad);
  }
});

test('not a zip: rejected cleanly', async () => {
  await assert.rejects(readZip(new Uint8Array(10)), /zip/i);
});

// ---- fix round 1: the zip as a whole is bounded
import { MAX_ENTRIES } from '../js/../v2/js/files.js';

// many central entries all pointing at one local bomb entry
function manyZip(n, names, raw) {
  const body = zlib.deflateRawSync(raw), nm = Buffer.from('x');
  const lh = Buffer.alloc(30); lh.writeUInt32LE(0x04034b50, 0); lh.writeUInt16LE(8, 8);
  lh.writeUInt32LE(body.length, 18); lh.writeUInt32LE(5, 22); lh.writeUInt16LE(1, 26);
  const cds = [];
  for (let i = 0; i < n; i++) {
    const name = Buffer.from(names(i));
    const cd = Buffer.alloc(46); cd.writeUInt32LE(0x02014b50, 0); cd.writeUInt16LE(8, 10);
    cd.writeUInt32LE(body.length, 20); cd.writeUInt32LE(5, 24); cd.writeUInt16LE(name.length, 28);
    cds.push(cd, name);
  }
  const cdBuf = Buffer.concat(cds), eo = Buffer.alloc(22);
  eo.writeUInt32LE(0x06054b50, 0); eo.writeUInt16LE(n, 8); eo.writeUInt16LE(n, 10);
  eo.writeUInt32LE(cdBuf.length, 12); eo.writeUInt32LE(30 + 1 + body.length, 16);
  return new Uint8Array(Buffer.concat([lh, nm, body, cdBuf, eo]));
}

test('many entries sharing one bomb: only theme paths are inflated, fast, bounded', async () => {
  const t0 = Date.now(), rss0 = process.memoryUsage().rss;
  const r = await readZip(manyZip(3000, (i) => i === 0 ? 'theme.json' : `junk/${i}.bin`, Buffer.alloc(32 * 1024 * 1024)));
  const ms = Date.now() - t0;
  console.log(`bomb zip: ${ms} ms, rss +${((process.memoryUsage().rss - rss0) / 1048576).toFixed(0)} MB`);
  assert.equal(r.entries.size, 1);
  assert.equal(r.entries.get('theme.json').bytes.length, CAP);
  assert.equal(r.ignored.length, 2999);
  assert.ok(ms < 3000, `took ${ms} ms`);
});

test('bomb entries that all are theme paths hit the total budget with a clear error', async () => {
  await assert.rejects(readZip(manyZip(MAX_ENTRIES, (i) => i === 0 ? 'theme.json' : `art/${i}.bin`, Buffer.alloc(1024 * 1024))), /too large/);
});

test('more entries than the cap is refused', async () => {
  await assert.rejects(readZip(manyZip(MAX_ENTRIES + 1, (i) => `a${i}`, Buffer.from('x'))), /too many entries/);
});

test('a stored entry whose header size disagrees with its data is ignored', async () => {
  const z = Buffer.from(makeZip([{ path: 'theme.json', data: Buffer.from('{"a":1}') }]));
  const cd = z.indexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]));
  z.writeUInt32LE(3, cd + 24);                                // usize 3, data 7
  const r = await readZip(new Uint8Array(z));
  assert.equal(r.entries.size, 0);
  assert.match(r.ignored[0], /sizes disagree/);
});

test('encrypted and zip64 entries are ignored with a reason', async () => {
  const z = Buffer.from(makeZip([{ path: 'theme.json', data: Buffer.from('{}') }, { path: 'screens/a.json', data: Buffer.from('{}') }]));
  const cd = z.indexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]));
  z.writeUInt16LE(z.readUInt16LE(cd + 8) | 1, cd + 8);       // theme.json encrypted
  const cd2 = z.indexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]), cd + 4);
  z.writeUInt32LE(0xFFFFFFFF, cd2 + 24);                      // screens/a.json zip64 marker
  const r = await readZip(new Uint8Array(z));
  assert.equal(r.entries.size, 0);
  assert.match(r.ignored.join('|'), /theme\.json \(encrypted\)/);
  assert.match(r.ignored.join('|'), /screens\/a\.json \(zip64/);
});

// ---- fix round 2: feed the inflater in slices and stop at the cap (a browser inflates a whole written chunk first)
import { inflateCapped, SLICE } from '../v2/js/files.js';

test('inflateCapped writes only a few slices (stream backpressure) past the cap, not the whole entry', async () => {
  const comp = zlib.deflateRawSync(Buffer.alloc(256 * 1024 * 1024));      // about 250 KB compressed, 16+ slices
  const total = Math.ceil(comp.length / SLICE);
  assert.ok(total > 8);
  const stats = { slices: 0 };
  const r = await inflateCapped(new Uint8Array(comp), stats);
  assert.equal(r.bytes.length, CAP);
  assert.equal(r.more, true);
  assert.ok(stats.slices <= 4, `wrote ${stats.slices} of ${total} slices`);
});

test('inflated and stored bytes are fresh buffers, not views of the source', async () => {
  const r = await inflateCapped(new Uint8Array(zlib.deflateRawSync(Buffer.from('hello'))));
  assert.equal(r.bytes.buffer.byteLength, 5);
  const z = new Uint8Array(makeZip([{ path: 'theme.json', data: Buffer.from('{"k":1}') }]));
  const { entries } = await readZip(z);
  z.fill(0);
  assert.equal(Buffer.from(entries.get('theme.json').bytes).toString(), '{"k":1}');
});

import { readSelected } from '../v2/js/files.js';
test('readSelected reads only the theme files, by name, under a nested root', async () => {
  const read = [];
  const names = ['t/theme.json', 't/screens/a.json', 't/art/x.bin', 't/movie.mp4', 't/notes/huge.bin', 'stray.txt'];
  const { entries, ignored } = await readSelected(names, async (p) => { read.push(p); return { bytes: new Uint8Array(1), size: 1 }; });
  assert.deepEqual([...entries.keys()].sort(), ['t/art/x.bin', 't/screens/a.json', 't/theme.json']);
  assert.deepEqual(read.sort(), [...entries.keys()].sort());
  assert.deepEqual(ignored.sort(), ['stray.txt', 't/movie.mp4', 't/notes/huge.bin']);
});
test('readSelected reads nothing when there is no theme.json', async () => {
  let n = 0;
  const { entries, ignored } = await readSelected(['a/b.json', 'huge.mp4'], async () => { n++; return { bytes: new Uint8Array(0), size: 0 }; });
  assert.equal(n, 0); assert.equal(entries.size, 0); assert.equal(ignored.length, 2);
});
