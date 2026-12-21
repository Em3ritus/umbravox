// Designer 2.0 viewer: which files make a theme, the zip reader and the built-in fetch. No DOM: tests run it in node.
// An entry is {bytes, size}: `bytes` holds at most CAP bytes, `size` is the real length (the bridge answers "too big" itself).
import limits from '../../js/limits.json' with { type: 'json' };
import { V2_PATH_RE, galleryEntry } from '../../js/share.js';
export const CAP = 262144;
// 2.0 alerts, layer 2: a video/<name>.vid can be as large as all of a theme's videos together (v2lim::MAX_VIDEO_TOTAL), so a
// video keeps up to that many bytes; every other file CAP.
export const VIDEO_CAP = limits.MAX_VIDEO_TOTAL;
export const capFor = (p) => (/(^|\/)video\/[^/]+$/.test(p) ? VIDEO_CAP : CAP);

export const MAX_ENTRIES = 4096, MAX_TOTAL = 64 * 1024 * 1024;   // zip entries read, and bytes copied from all of them
const keep = (p) => p === 'theme.json' || /^(screens|sets)\/[^/]+\.json$/.test(p) || /^(art|fonts|video)\/[^/]+$/.test(p);

// Which of these paths are the theme, by name alone: {prefix, kept: Set}. The theme root is the shallowest theme.json at
// depth <= 1; kept are the allowed paths under it.
export function selectPaths(paths) {
  const roots = [];
  for (const p of paths) {
    const parts = p.split('/');
    if (parts[parts.length - 1] === 'theme.json' && parts.length <= 2) roots.push(p);
  }
  roots.sort((a, b) => a.split('/').length - b.split('/').length || (a < b ? -1 : 1));
  const kept = new Set();
  if (roots.length === 0) return { prefix: null, kept };
  const prefix = roots[0].slice(0, roots[0].length - 'theme.json'.length);
  for (const p of paths) if (p.startsWith(prefix) && keep(p.slice(prefix.length))) kept.add(p);
  return { prefix, kept };
}

// Folder pick: choose the theme from the names alone, then call read(path) for the kept paths only (never for a stray file).
// read returns {bytes, size}. Returns {entries, ignored} like readZip.
export async function readSelected(paths, read) {
  const { kept } = selectPaths(paths);
  const entries = new Map(), ignored = [];
  for (const p of paths) {
    if (kept.has(p)) entries.set(p, await read(p));
    else ignored.push(p);
  }
  return { entries, ignored };
}

export function themeFiles(entries) {
  const { prefix, kept } = selectPaths([...entries.keys()]);
  const files = new Map(), ignored = [];
  for (const [p, e] of entries) {
    if (kept.has(p)) { const cap = capFor(p); files.set(p.slice(prefix.length), { bytes: e.bytes.length > cap ? e.bytes.subarray(0, cap) : e.bytes, size: e.size }); }
    else ignored.push(p);
  }
  return { files, ignored };
}

const u16 = (d, o) => d[o] | (d[o + 1] << 8);
const u32 = (d, o) => (d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)) >>> 0;
const unsafe = (p) => p === '' || p.startsWith('/') || p.includes('\\') || p.split('/').includes('..');

// Inflate raw deflate data, reading no more than cap + 1 bytes of output (CAP unless given). A browser inflates a whole written chunk before
// the reader sees anything, so the compressed bytes go in SLICE at a time and the writing stops once the cap is passed.
// `stats.slices` (optional) counts the slices written, for the test.
export const SLICE = 16384;
export async function inflateCapped(data, stats, cap = CAP) {
  const ds = new DecompressionStream('deflate-raw');
  const writer = ds.writable.getWriter(), rd = ds.readable.getReader();
  const out = new Uint8Array(cap + 1);
  let n = 0, stop = false;
  const feed = (async () => {
    try {
      for (let i = 0; i < data.length && !stop; i += SLICE) {
        if (stats) stats.slices++;
        await writer.write(data.subarray(i, i + SLICE));
      }
      if (!stop) await writer.close();
    } catch { /* aborted, or bad data: the reader side reports it */ }
  })();
  try {
    while (n <= cap) {
      const { done, value } = await rd.read();
      if (done) break;
      const take = Math.min(value.length, out.length - n);
      out.set(value.subarray(0, take), n); n += take;
    }
  } finally {
    stop = true;
    rd.cancel().catch(() => {});
    writer.abort().catch(() => {});
    await feed;
  }
  return { bytes: out.slice(0, Math.min(n, cap)), more: n > cap };
}

// Zip bytes -> {entries: Map<path, {bytes, size}>, ignored: string[]}. Stored (0) and deflate (8) only; others are
// listed in `ignored` with a reason. Throws only when the file is not a zip at all.
export async function readZip(zip) {
  let eo = -1;
  for (let i = zip.length - 22; i >= Math.max(0, zip.length - 22 - 65535); i--) if (u32(zip, i) === 0x06054b50) { eo = i; break; }
  if (eo < 0) throw new Error('not a zip file');
  const count = u16(zip, eo + 10);
  if (count > MAX_ENTRIES) throw new Error(`zip has too many entries (${count}, at most ${MAX_ENTRIES})`);
  let o = u32(zip, eo + 16);
  const recs = [], ignored = [];
  const dec = new TextDecoder();
  for (let k = 0; k < count; k++) {                           // 1: the directory, names only
    if (o + 46 > zip.length || u32(zip, o) !== 0x02014b50) throw new Error('damaged zip directory');
    const flags = u16(zip, o + 8), method = u16(zip, o + 10), csize = u32(zip, o + 20), usize = u32(zip, o + 24);
    const nl = u16(zip, o + 28), xl = u16(zip, o + 30), cl = u16(zip, o + 32), lho = u32(zip, o + 42);
    const name = dec.decode(zip.subarray(o + 46, o + 46 + nl));
    o += 46 + nl + xl + cl;
    if (name.endsWith('/')) continue;                         // a folder
    recs.push({ name, flags, method, csize, usize, lho });
  }
  const ok = recs.filter((r) => !unsafe(r.name));
  for (const r of recs) if (unsafe(r.name)) ignored.push(`${r.name} (unsafe path)`);
  const { kept } = selectPaths(ok.map((r) => r.name));
  const entries = new Map();
  let total = 0;
  for (const r of ok) {                                       // 2: inflate only what the theme can use
    const { name, flags, method, csize, usize, lho } = r;
    if (!kept.has(name)) { ignored.push(name); continue; }
    if (flags & 1) { ignored.push(`${name} (encrypted)`); continue; }
    if (csize === 0xFFFFFFFF || usize === 0xFFFFFFFF || lho === 0xFFFFFFFF) { ignored.push(`${name} (zip64 not supported)`); continue; }
    if (method !== 0 && method !== 8) { ignored.push(`${name} (unsupported zip method ${method})`); continue; }
    if (lho + 30 > zip.length || u32(zip, lho) !== 0x04034b50) { ignored.push(`${name} (damaged entry)`); continue; }
    const ds = lho + 30 + u16(zip, lho + 26) + u16(zip, lho + 28);
    if (ds + csize > zip.length) { ignored.push(`${name} (truncated entry)`); continue; }
    if (method === 0 && csize !== usize) { ignored.push(`${name} (damaged entry: sizes disagree)`); continue; }
    const raw = zip.subarray(ds, ds + csize);
    try {
      let e;
      const cap = capFor(name);
      if (method === 0) e = { bytes: raw.slice(0, cap), size: csize };
      else {
        const x = await inflateCapped(raw, undefined, cap);
        e = { bytes: x.bytes, size: x.more ? Math.max(usize, cap + 1) : x.bytes.length };
      }
      total += e.bytes.length;
      if (total > MAX_TOTAL) throw new Error('zip is too large to read');
      entries.set(name, e);
    } catch (err) {
      if (/too large/.test(err.message)) throw err;
      ignored.push(`${name} (could not be inflated)`);
    }
  }
  return { entries, ignored };
}

// A theme served beside the page (built-in, blank, example, gallery): theme.json, then the screens, sets, art, fonts and videos it names.
export async function fetchBuiltin(base, fetchFn = fetch) {
  const get = async (p) => {
    const r = await fetchFn(base + p);
    if (!r.ok) throw new Error(`${p}: HTTP ${r.status}`);
    const bytes = new Uint8Array(await r.arrayBuffer());
    return { bytes, size: bytes.length };
  };
  const out = new Map();
  const th = await get('theme.json');
  out.set('theme.json', th);
  const m = JSON.parse(new TextDecoder().decode(th.bytes));
  for (const id of m.screens || []) out.set(`screens/${id}.json`, await get(`screens/${id}.json`));
  for (const id of m.sets || []) out.set(`sets/${id}.json`, await get(`sets/${id}.json`));
  for (const [key, dir] of [['art', 'art'], ['fonts', 'fonts'], ['videos', 'video']])   // a gallery theme's pictures, fonts, videos
    for (const f of m[key] || []) out.set(`${dir}/${f}`, await get(`${dir}/${f}`));
  return out;
}

// Gallery fetch: the listed files only, each capped by its kind (the data is public input). -> Map path -> {bytes, size}, in listed order.
const LISTED_CAP = (p) => (p === 'theme.json' ? 8192 : /^(screens|sets)\//.test(p) ? 16384 : p.startsWith('art/') ? 196608 : p.startsWith('fonts/') ? 12800 : 393216);
export async function fetchListed(base, files, fetchFn = fetch) {
  const out = new Map();
  for (const p of files) {
    if (!V2_PATH_RE.test(p)) throw new Error(`${p}: not an allowed file name`);
    const cap = LISTED_CAP(p);
    const r = await fetchFn(base + p);
    if (!r.ok) throw new Error(`${p}: HTTP ${r.status}`);
    const len = Number(r.headers && r.headers.get ? r.headers.get('content-length') : NaN);
    if (len > cap) throw new Error(`${p}: too big`);
    const bytes = new Uint8Array(await r.arrayBuffer());
    if (bytes.length > cap) throw new Error(`${p}: too big`);
    out.set(p, { bytes, size: bytes.length });
  }
  return out;
}

// Open a gallery theme: its index entry, then its listed files. Never throws: -> {ok:true, entry, files} or {ok:false, why}
// with a plain reason (no browser or parser wording).
export async function loadGalleryTheme(site, folder, fetchFn = fetch) {
  let idx;
  try {
    const r = await fetchFn(site + 'index.json');
    if (!r.ok) return { ok: false, why: 'the gallery list could not be read' };
    idx = await r.json();
  } catch (e) {
    return { ok: false, why: e instanceof SyntaxError ? 'the gallery list could not be read' : 'the gallery could not be reached' };
  }
  const g = galleryEntry(idx, folder);
  if (!g.ok) return g;
  try {
    return { ok: true, entry: g.entry, files: await fetchListed(site + 'themes/' + folder + '/', g.entry.files, fetchFn) };
  } catch (e) {
    return { ok: false, why: /^(\S+: )(HTTP \d+|too big|not an allowed file name)$/.test(e.message) ? e.message : 'the gallery could not be reached' };
  }
}
