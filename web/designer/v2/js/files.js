// Designer 2.0 viewer: which files make a theme, the zip reader and the built-in fetch. No DOM: tests run it in node.
// An entry is {bytes, size}: `bytes` holds at most CAP bytes, `size` is the real length (the bridge answers "too big" itself).
export const CAP = 262144;

const keep = (p) => p === 'theme.json' || /^(screens|sets)\/[^/]+\.json$/.test(p) || /^(art|fonts)\/[^/]+$/.test(p);

export function themeFiles(entries) {
  const roots = [];                                           // theme.json at depth <= 1
  for (const p of entries.keys()) {
    const parts = p.split('/');
    if (parts[parts.length - 1] === 'theme.json' && parts.length <= 2) roots.push(p);
  }
  roots.sort((a, b) => a.split('/').length - b.split('/').length || (a < b ? -1 : 1));
  const files = new Map(), ignored = [];
  const rootPath = roots[0];
  const prefix = rootPath === undefined ? null : rootPath.slice(0, rootPath.length - 'theme.json'.length);
  for (const [p, e] of entries) {
    const rel = prefix !== null && p.startsWith(prefix) ? p.slice(prefix.length) : null;
    if (rel !== null && keep(rel)) files.set(rel, { bytes: e.bytes.length > CAP ? e.bytes.subarray(0, CAP) : e.bytes, size: e.size });
    else ignored.push(p);
  }
  return { files, ignored };
}

const u16 = (d, o) => d[o] | (d[o + 1] << 8);
const u32 = (d, o) => (d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)) >>> 0;
const unsafe = (p) => p === '' || p.startsWith('/') || p.includes('\\') || p.split('/').includes('..');

// Inflate raw deflate data but read no more than CAP + 1 bytes of output (a bomb must not hang the tab).
async function inflateCapped(data) {
  const rd = new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate-raw')).getReader();
  const out = new Uint8Array(CAP + 1);
  let n = 0;
  try {
    while (n <= CAP) {
      const { done, value } = await rd.read();
      if (done) break;
      const take = Math.min(value.length, out.length - n);
      out.set(value.subarray(0, take), n); n += take;
    }
  } finally { rd.cancel().catch(() => {}); }
  return { bytes: out.subarray(0, Math.min(n, CAP)), more: n > CAP };
}

// Zip bytes -> {entries: Map<path, {bytes, size}>, ignored: string[]}. Stored (0) and deflate (8) only; others are
// listed in `ignored` with a reason. Throws only when the file is not a zip at all.
export async function readZip(zip) {
  let eo = -1;
  for (let i = zip.length - 22; i >= Math.max(0, zip.length - 22 - 65535); i--) if (u32(zip, i) === 0x06054b50) { eo = i; break; }
  if (eo < 0) throw new Error('not a zip file');
  const count = u16(zip, eo + 10);
  let o = u32(zip, eo + 16);
  const entries = new Map(), ignored = [];
  const dec = new TextDecoder();
  for (let k = 0; k < count; k++) {
    if (o + 46 > zip.length || u32(zip, o) !== 0x02014b50) throw new Error('damaged zip directory');
    const method = u16(zip, o + 10), csize = u32(zip, o + 20), usize = u32(zip, o + 24);
    const nl = u16(zip, o + 28), xl = u16(zip, o + 30), cl = u16(zip, o + 32), lho = u32(zip, o + 42);
    const name = dec.decode(zip.subarray(o + 46, o + 46 + nl));
    o += 46 + nl + xl + cl;
    if (name.endsWith('/')) continue;                         // a folder
    if (unsafe(name)) { ignored.push(`${name} (unsafe path)`); continue; }
    if (method !== 0 && method !== 8) { ignored.push(`${name} (unsupported zip method ${method})`); continue; }
    if (lho + 30 > zip.length || u32(zip, lho) !== 0x04034b50) { ignored.push(`${name} (damaged entry)`); continue; }
    const ds = lho + 30 + u16(zip, lho + 26) + u16(zip, lho + 28);
    if (ds + csize > zip.length) { ignored.push(`${name} (truncated entry)`); continue; }
    const raw = zip.subarray(ds, ds + csize);
    try {
      if (method === 0) entries.set(name, { bytes: raw.slice(0, CAP), size: usize });
      else {
        const r = await inflateCapped(raw);
        entries.set(name, { bytes: r.bytes, size: r.more ? Math.max(usize, CAP + 1) : r.bytes.length });
      }
    } catch { ignored.push(`${name} (could not be inflated)`); }
  }
  return { entries, ignored };
}

// The built-in theme served beside the page: theme.json, then the screens and sets it names.
export async function fetchBuiltin(base) {
  const get = async (p) => {
    const r = await fetch(base + p);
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
  return out;
}
