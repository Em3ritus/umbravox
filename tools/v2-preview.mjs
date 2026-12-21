#!/usr/bin/env node
// Check and draw a 2.0 (format 2) theme folder with the device's own loader and drawing code (the designer's WebAssembly).
//
//   node tools/v2-preview.mjs <theme-folder> --palette N --out <dir>
//
// Exit 0: writes <dir>/<screen id>.png per screen (manifest order) and <dir>/check.json
//   {palette, screens:[ids], meters:{"0":[status per screen],..,"3":[..]}}; a palette past 3 adds its own key ("10": [..]).
// Exit 1: one refusal line on stdout, nothing written. Exit 2: usage. Exit 3: cannot run (preview not built, internal error).
// Palettes: the bundled palettes by id (PALETTES below; 10 GRIMOIRE; empty or unknown: 0). Only files matching the path rule are read.
// Needs the preview built first: tools/build-designer-wasm.sh. The community repository's checks call this.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { createV2, problemLine } from '../web/designer/v2/js/bridge.js';
import { downloadGate } from '../web/designer/v2/js/canvas.js';
import { V2_PATH_RE } from '../web/designer/js/share.js';
import { encodePng } from './png.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
// The device's bundled palettes in id order (ui/palette.h ThemeId); the gallery judges speed under the first four.
const PALETTES = ['UMBRAVOX', 'BAPH0MAU5', 'COSMIC MUFFIN', 'SLICK', 'EMBER', 'SKULD', 'GLACIER', 'OBSIDIAN', 'CYBER', 'ULTRAVIOLET', 'GRIMOIRE'];
const USAGE = 'usage: node tools/v2-preview.mjs <theme-folder> --palette N --out <dir>\n  palettes: ' + PALETTES.map((n, i) => i + ' ' + n).join(', ') + '\n';

// files: Map<path, {bytes, size}>. -> {ok:true, screens:[id], meters:{0..3:[status]}} | {ok:false, line}
export function checkTheme(v2, files, palette) {
  const r = v2.load(files);
  const ids = (r.screens || []).map((s) => s.id);
  const statusesAt = (p) => ids.map((_, i) => v2.meter(i, p)?.status ?? 'red');
  const gate = downloadGate(r, r.ok ? statusesAt(palette) : []);
  if (!r.ok) return { ok: false, line: 'The device would refuse this theme: ' + (r.problems?.length ? problemLine(r.problems[0]) : r.why) };
  if (!gate.ok) {
    const at = statusesAt(palette).indexOf('red');
    return { ok: false, line: `The screen ${ids[at]} is too slow for the device under the ${PALETTES[palette]} palette.` };
  }
  const meters = { 0: statusesAt(0), 1: statusesAt(1), 2: statusesAt(2), 3: statusesAt(3) };
  if (palette > 3) meters[palette] = statusesAt(palette);
  return { ok: true, screens: ids, meters };
}

// The device's per-file size caps (bytes); a bigger file is refused without being read.
const CAPS = [[/^theme\.json$/, 8192], [/^(screens|sets)\//, 16384], [/^art\//, 196608], [/^fonts\//, 12800], [/^video\//, 393216]];
class TooBig extends Error {}

function readTheme(dir) {
  const files = new Map();
  const walk = (rel) => {
    for (const n of fs.readdirSync(path.join(dir, rel)).sort()) {
      const r = rel ? rel + '/' + n : n, s = fs.lstatSync(path.join(dir, r));
      if (s.isDirectory()) walk(r);
      else if (s.isFile() && V2_PATH_RE.test(r)) {
        if (s.size > CAPS.find(([re]) => re.test(r))[1]) throw new TooBig('The file ' + r + ' is too big for the device.');
        const bytes = new Uint8Array(fs.readFileSync(path.join(dir, r))); files.set(r, { bytes, size: bytes.length }); }
    }
  };
  walk('');
  return files;
}

async function main(args) {
  const o = args.indexOf('--palette'), q = args.indexOf('--out');
  const skip = new Set([o, o + 1, q, q + 1].filter((i, k) => (k < 2 ? o : q) >= 0 && i >= 0));   // flag and value indexes, only for flags present
  const rest = args.filter((_, i) => !skip.has(i));
  if (rest.length !== 1 || q < 0 || q === args.length - 1 || (o >= 0 && o === args.length - 1)) {
    process.stderr.write(USAGE);
    return 2;
  }
  const folder = rest[0], out = args[q + 1];
  const pn = o >= 0 ? Number(args[o + 1]) : 0, palette = Number.isInteger(pn) && pn >= 0 && pn < PALETTES.length && args[o + 1] !== '' ? pn : 0;
  try {
    const st = fs.statSync(folder, { throwIfNoEntry: false });
    if (!st || !st.isDirectory()) { process.stderr.write('v2-preview: not a folder: ' + folder + '\n'); return 2; }
    const wasm = path.join(ROOT, 'web/designer/wasm/uv_preview.js');
    if (!fs.existsSync(wasm)) { process.stderr.write('v2-preview: the preview is not built: run tools/build-designer-wasm.sh\n'); return 3; }
    const v2 = createV2(await (await import(pathToFileURL(wasm).href)).default());
    let files;
    try { files = readTheme(folder); } catch (e) { if (e instanceof TooBig) { process.stdout.write(e.message + '\n'); return 1; } throw e; }
    const r = checkTheme(v2, files, palette);
    if (!r.ok) { process.stdout.write(r.line + '\n'); return 1; }
    const pngs = r.screens.map((id, i) => {
      const img = v2.render(i, palette);
      if (!img) throw new Error('screen ' + id + ' did not draw');
      return { file: id + '.png', data: encodePng(img.data, img.width, img.height) };
    });
    fs.mkdirSync(out, { recursive: true });                 // nothing is written unless every picture rendered
    for (const p of pngs) fs.writeFileSync(path.join(out, p.file), p.data);
    fs.writeFileSync(path.join(out, 'check.json'), JSON.stringify({ palette, screens: r.screens, meters: r.meters }));
    return 0;
  } catch (e) {
    process.stderr.write('v2-preview: ' + String(e.message).replace(/\s+/g, ' ').trim() + '\n');
    return 3;
  }
}

const real = (p) => { try { return fs.realpathSync(p); } catch { return path.resolve(p); } };
// Compare real paths: called through a symlink, argv[1] is the link but import.meta.url is the target.
if (process.argv[1] && real(process.argv[1]) === real(fileURLToPath(import.meta.url))) process.exitCode = await main(process.argv.slice(2));
