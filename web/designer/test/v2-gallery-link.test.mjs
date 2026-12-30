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

test('galleryEntry: a palette that is not a built-in one becomes 0', () => {
  for (const p of [11, -1, 1.5, '2', undefined]) assert.equal(galleryEntry(idx({ ...good, palette: p }), 'neon').entry.palette, 0, String(p));
  assert.equal(galleryEntry(idx({ ...good, palette: 3 }), 'neon').entry.palette, 3);
  assert.equal(galleryEntry(idx({ ...good, palette: 10 }), 'neon').entry.palette, 10, 'GRIMOIRE');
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

// --- fix round 1: plain failures, and the draft is kept as Previous save before a gallery theme replaces it
import { loadGalleryTheme } from '../v2/js/files.js';
import { createAutosave, memoryStore } from '../v2/js/autosave.js';

const SITE = 'http://s/';
const site = (over = {}) => async (url) => {
  const p = url.slice(SITE.length);
  if (over[p] instanceof Error) throw over[p];
  if (p === 'index.json') return { ok: (over.indexStatus || 200) === 200, status: over.indexStatus || 200, headers: { get: () => null }, json: async () => { if (over.badJson) throw new SyntaxError("Unexpected token '<'"); return { themes: [good] }; } };
  return { ok: true, status: 200, headers: { get: () => null }, arrayBuffer: async () => new Uint8Array(5).buffer };
};

test('loadGalleryTheme returns the entry and files', async () => {
  const r = await loadGalleryTheme(SITE, 'neon', site());
  assert.equal(r.ok, true);
  assert.deepEqual([...r.files.keys()], good.files);
  assert.equal(r.entry.palette, 1);
});

test('loadGalleryTheme says plainly why it failed', async () => {
  const plain = (why) => assert.ok(!/Unexpected|Failed to fetch|TypeError|JSON/.test(why), why);
  let r = await loadGalleryTheme(SITE, 'neon', site({ indexStatus: 404 }));
  assert.equal(r.ok, false); assert.equal(r.why, 'the gallery list could not be read'); plain(r.why);
  r = await loadGalleryTheme(SITE, 'neon', site({ badJson: true }));
  assert.equal(r.why, 'the gallery list could not be read');
  r = await loadGalleryTheme(SITE, 'neon', site({ 'index.json': new TypeError('Failed to fetch') }));
  assert.equal(r.why, 'the gallery could not be reached');
  r = await loadGalleryTheme(SITE, 'neon', site({ 'themes/neon/theme.json': new TypeError('Failed to fetch') }));
  assert.equal(r.why, 'the gallery could not be reached');
  r = await loadGalleryTheme(SITE, 'nope', site());
  assert.equal(r.ok, false); assert.equal(r.why, 'the gallery does not list it');
});

test('keepCurrent copies the saved draft to Previous save even when the identity is the same', async () => {
  const files = new Map([['theme.json', { bytes: new TextEncoder().encode('{"name":"A","author":"","screens":["s"]}'), size: 40 }]]);
  const store = memoryStore(), prev = memoryStore();
  const a = createAutosave(store, { delay: 1, prev });
  a.schedule(files); await new Promise((r) => setTimeout(r, 20)); await a.flushed();
  assert.equal(await a.previous(), null);
  await a.keepCurrent();
  assert.ok((await a.previous()).files.has('theme.json'));
  assert.ok(await a.restore());                         // the draft itself is still the current save
});

// The Gallery picker and the Blank / Example buttons open a folder through fetchBuiltin: a theme with pictures and fonts
// (GRIMOIRE) needs them fetched too, or the loader refuses it ("art ... not listed" / a missing file).
test('fetchBuiltin also fetches the art, fonts and videos theme.json lists', async () => {
  const { fetchBuiltin } = await import('../v2/js/files.js');
  const manifest = { format: 2, screens: ['scan'], sets: ['bars'], art: ['frame.art'], fonts: ['carved.fnt'], videos: ['v.vid'] };
  const body = { 'theme.json': new TextEncoder().encode(JSON.stringify(manifest)) };
  const seen = [];
  const fetchFn = async (url) => {
    const p = url.slice('http://x/'.length);
    seen.push(p);
    const bytes = body[p] || new Uint8Array(3);
    return { ok: true, status: 200, arrayBuffer: async () => bytes.buffer };
  };
  const m = await fetchBuiltin('http://x/', fetchFn);
  assert.deepEqual([...m.keys()], ['theme.json', 'screens/scan.json', 'sets/bars.json', 'art/frame.art', 'fonts/carved.fnt', 'video/v.vid']);
  assert.deepEqual(seen, [...m.keys()]);
});

test('every palette in the 2.0 editor can be shared: the form offers as many as the device has, in its order', async () => {
  const { createV2 } = await import('../v2/js/bridge.js');
  const { loadModule } = await import('./_v2wasm.mjs');
  const { PALETTE_OPTIONS } = await import('../js/share.js');
  const have = createV2(await loadModule()).palettes();
  assert.equal(PALETTE_OPTIONS.length, have.length);
  have.forEach((n, i) => assert.ok(n.toUpperCase().includes(PALETTE_OPTIONS[i]), `${i}: ${n} / ${PALETTE_OPTIONS[i]}`));
});
