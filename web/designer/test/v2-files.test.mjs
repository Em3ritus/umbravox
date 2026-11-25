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
  const r = await readZip(deflZip('art/big.bin', raw, 5));        // the header lies about the size
  const e = r.entries.get('art/big.bin');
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
