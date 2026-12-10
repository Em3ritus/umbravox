// ?theme=<folder>: the entry check on the gallery index and the capped, listed-only fetch. The data is public input.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { galleryEntry } from '../js/share.js';
import { fetchListed } from '../v2/js/files.js';

const good = { folder: 'neon', name: 'NEON', format: 2, palette: 1, screens: ['scan'], files: ['theme.json', 'screens/scan.json', 'art/logo.art'] };
const idx = (e) => ({ themes: [e] });

test('galleryEntry accepts a good entry', () => {
  const r = galleryEntry(idx(good), 'neon');
  assert.equal(r.ok, true);
  assert.equal(r.entry.name, 'NEON');
  assert.equal(r.entry.palette, 1);
});

test('galleryEntry refuses a bad folder, an unlisted folder and format 1', () => {
  assert.equal(galleryEntry(idx(good), '../x').ok, false);
  assert.equal(galleryEntry(idx(good), 'other').ok, false);
  assert.equal(galleryEntry(idx({ ...good, format: 1 }), 'neon').ok, false);
  const { format, ...noFormat } = good;
  assert.equal(galleryEntry(idx(noFormat), 'neon').ok, false);
  assert.equal(galleryEntry(null, 'neon').ok, false);
  assert.equal(galleryEntry({ themes: 5 }, 'neon').ok, false);
});

test('galleryEntry refuses a bad listed path', () => {
  for (const p of ['screens/A.json', '../theme.json', 'x/y/z.json']) {
    assert.equal(galleryEntry(idx({ ...good, files: ['theme.json', p] }), 'neon').ok, false, p);
  }
  assert.equal(galleryEntry(idx({ ...good, files: ['theme.json', 5] }), 'neon').ok, false);
});

test('galleryEntry refuses 65 files and a list with no theme.json', () => {
  const many = ['theme.json', ...Array.from({ length: 64 }, (_, i) => `art/a${i}.art`)];
  assert.equal(many.length, 65);
  assert.equal(galleryEntry(idx({ ...good, files: many }), 'neon').ok, false);
  assert.equal(galleryEntry(idx({ ...good, files: many.slice(0, 64) }), 'neon').ok, true);
  assert.equal(galleryEntry(idx({ ...good, files: ['screens/scan.json'] }), 'neon').ok, false);
});

test('galleryEntry: a palette outside 0-3 becomes 0', () => {
  for (const p of [9, -1, 1.5, '2', undefined]) assert.equal(galleryEntry(idx({ ...good, palette: p }), 'neon').entry.palette, 0, String(p));
  assert.equal(galleryEntry(idx({ ...good, palette: 3 }), 'neon').entry.palette, 3);
});

const stub = (sizes, status = {}) => async (url) => {
  const p = url.slice('http://x/'.length);
  const st = status[p] || 200;
  const n = sizes[p] ?? 10;
  return { ok: st === 200, status: st, headers: { get: () => null }, arrayBuffer: async () => new Uint8Array(n).buffer };
};

test('fetchListed returns the map in listed order', async () => {
  const files = ['theme.json', 'screens/scan.json', 'art/logo.art'];
  const m = await fetchListed('http://x/', files, stub({}));
  assert.deepEqual([...m.keys()], files);
  assert.equal(m.get('art/logo.art').size, 10);
  assert.equal(m.get('art/logo.art').bytes.length, 10);
});

test('fetchListed: a 404 names the file', async () => {
  await assert.rejects(fetchListed('http://x/', ['theme.json', 'screens/scan.json'], stub({}, { 'screens/scan.json': 404 })),
    { message: 'screens/scan.json: HTTP 404' });
});

test('fetchListed enforces the per-kind caps', async () => {
  await assert.rejects(fetchListed('http://x/', ['art/logo.art'], stub({ 'art/logo.art': 196609 })), /art\/logo\.art/);
  assert.ok((await fetchListed('http://x/', ['art/logo.art'], stub({ 'art/logo.art': 196608 }))).has('art/logo.art'));
  await assert.rejects(fetchListed('http://x/', ['theme.json'], stub({ 'theme.json': 8193 })), /theme\.json/);
  await assert.rejects(fetchListed('http://x/', ['screens/scan.json'], stub({ 'screens/scan.json': 16385 })), /scan\.json/);
  await assert.rejects(fetchListed('http://x/', ['sets/a.json'], stub({ 'sets/a.json': 16385 })), /a\.json/);
  await assert.rejects(fetchListed('http://x/', ['fonts/f.fnt'], stub({ 'fonts/f.fnt': 12801 })), /f\.fnt/);
  await assert.rejects(fetchListed('http://x/', ['video/v.vid'], stub({ 'video/v.vid': 393217 })), /v\.vid/);
  assert.ok((await fetchListed('http://x/', ['video/v.vid'], stub({ 'video/v.vid': 393216 }))).has('video/v.vid'));
});

test('fetchListed refuses a path outside the rule and a big Content-Length early', async () => {
  await assert.rejects(fetchListed('http://x/', ['../theme.json'], stub({})), /\.\.\/theme\.json/);
  let read = false;
  const f = async () => ({ ok: true, status: 200, headers: { get: () => '999999' }, arrayBuffer: async () => { read = true; return new ArrayBuffer(1); } });
  await assert.rejects(fetchListed('http://x/', ['theme.json'], f), /theme\.json/);
  assert.equal(read, false);
});
