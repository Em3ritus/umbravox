// Shared by the Designer 2.0 wasm tests (not a test file itself): the uv2_* bridge's module and its file/render helpers.
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import { ROOT } from './_util.mjs';

let M;
// Build the designer wasm and instantiate it once; later callers get the same module.
export async function loadModule() {
  if (M) return M;
  const b = spawnSync('bash', [path.join(ROOT, 'tools/build-designer-wasm.sh')], { encoding: 'utf8' });
  if (b.status !== 0) throw new Error(b.stdout + b.stderr);
  M = await (await import(pathToFileURL(path.join(ROOT, 'web/designer/wasm/uv_preview.js')).href)).default();
  return M;
}

export const W = 480, H = 320;
export const walk = (dir, rel = '') => {
  const out = {};
  for (const n of fs.readdirSync(path.join(dir, rel)).sort()) {
    const r = rel ? `${rel}/${n}` : n;
    if (fs.statSync(path.join(dir, r)).isDirectory()) Object.assign(out, walk(dir, r));
    else out[r] = fs.readFileSync(path.join(dir, r));
  }
  return out;
};

export function addFile(p, data, size = data.length, n = data.length) {
  const ptr = M._malloc(Math.max(1, data.length));
  M.HEAPU8.set(data, ptr);
  const s = M._malloc(Buffer.byteLength(p) + 1);
  M.HEAPU8.set(Buffer.concat([Buffer.from(p), Buffer.from([0])]), s);
  M._uv2_add_file(s, ptr, n, size);
  M._free(s); M._free(ptr);
}
export function loadFiles(files, io = { size: {}, fail: new Set() }) {
  M._uv2_clear();
  for (const [p, d] of Object.entries(files)) {
    if (io.fail.has(p)) addFile(p, d, d.length, -1);          // n < 0: a read of this file fails with an I/O error
    else addFile(p, d, p in io.size ? io.size[p] : d.length);
  }
  const ok = M._uv2_load();
  return { ok, why: M.UTF8ToString(M._uv2_why()) };
}
export const str = (p) => M.UTF8ToString(p);
export const fb = (screen, pal) => {
  const p = M._uv2_render(screen, pal);
  return p ? Buffer.from(M.HEAPU8.slice(p, p + W * H * 2)) : null;
};
export function fnv(buf) {
  let h = 2166136261;
  for (const b of buf) h = Math.imul(h ^ b, 16777619) >>> 0;
  return h.toString(16).padStart(8, '0');
}
export const ids = () => Array.from({ length: M._uv2_screen_count() }, (_, i) => str(M._uv2_screen_id(i)));

