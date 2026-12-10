// Designer 2.0: install a format-2 theme on the board's SD card over its USB cable (Web Serial), then select it by
// writing /themes/v2.txt (the file THEMES > USE writes). It speaks the SD-install protocol of device/sdcmd.h through
// the v1 pieces in ../../js/usbinstall.js (one shared Session: drain, settle, listing, per-file upload), with its own
// allow list and reply parser for the format-2 paths. Pure: no DOM; the port is injected as in usbinstall.js.
//
// SECURITY RULE (as v1, from the security review of the serial console): this page sends ONLY a lone newline,
// `SDLS /themes`, `SDPUT` of a format-2 theme file or /themes/v2.txt, `D`, `END` and `ABORT`. The device's delete,
// remove-folder and restart commands act without any confirmation on the device, so they are never built, never
// offered, and isAllowedV2() refuses anything else before a byte is written. Files an older install left in the
// folder stay there (the loader reads only what theme.json lists); deleting stays with tools/sdput.py.
// Device output is untrusted text: replies are matched against a strict grammar; callers show it with textContent.
import limits from '../../js/limits.json' with { type: 'json' };
import { Session, makeReplyParser, folderOk, Cancelled } from '../../js/usbinstall.js';
import { downloadGate } from './canvas.js';

export const LINE_CAP = 200;                  // sdcmd::LINE_CAP
// device/sdcmd.h: TOTAL_MS and totalMsFor(size), the device's own per-file limit.
export const TOTAL_MS = 120000;
export const totalMsFor = (size) => (size <= 9728 ? TOTAL_MS : TOTAL_MS + (size >> 10) * 300);
export const MARGIN_MS = 2000;                // the page gives up this long before the device would
// Size caps (device/sdcmd.h maxSize): theme.json max(themepack::MAX_JSON, v2lim::MAX_MANIFEST), ui/v2/limits.h
// MAX_SCREEN_FILE / MAX_SET_FILE, artpack::MAX_ART, fontpack::MAX_FONT, v2lim::MAX_VIDEO_TOTAL (2.0 alerts, layer 2: one video
// may be all of a theme's video bytes), V2TXT_MAX.
export const CAPS = { 'theme.json': 8192, screens: 16384, sets: 16384, art: limits.MAX_ART, fonts: limits.MAX_FONT, video: limits.MAX_VIDEO_TOTAL, 'v2.txt': 64 };

// The loader's name rules (ui/v2/loader.cpp idOk, fileNameOk): lower case only, as the device compares exactly.
const ID = '[a-z0-9_]{1,15}', NAME = '[a-z0-9_-]{1,19}', FOLDER = '[A-Za-z0-9_-]{1,31}';
const V2_PATH = '/themes/(?:v2\\.txt|' + FOLDER + '/(?:theme\\.json|screens/' + ID + '\\.json|sets/' + ID + '\\.json|art/' +
  NAME + '\\.art|fonts/' + NAME + '\\.fnt|video/' + NAME + '\\.vid))';
const DEC = '(?:0|[1-9][0-9]{0,9})';
const R_SDPUT = new RegExp('^SDPUT (' + V2_PATH + ') [1-9][0-9]{0,9} [0-9a-f]{8}$');
const ALLOWED = [
  /^$/,                                                     // a lone newline: ends any partial line (the listing probe)
  /^SDLS \/themes$/,
  R_SDPUT,
  new RegExp('^D ' + DEC + ' (?:[0-9a-f]{2}){1,96}$'),
  /^END$/,
  /^ABORT$/,
];
// A path the regex took: the folder and a file's base name are not DOS device names (folderOk checks both shapes).
function v2PathOk(p) {
  if (p === '/themes/v2.txt') return true;
  const parts = p.split('/');                               // '', 'themes', folder, file | sub, file
  if (!folderOk(parts[2])) return false;
  return parts.length === 4 || folderOk(parts[4].replace(/\.[a-z]+$/, ''));
}
// The whole send-side vocabulary. Anything else is refused before it is written.
export function isAllowedV2(line) {
  if (typeof line !== 'string' || line.length > LINE_CAP) return false;
  const i = ALLOWED.findIndex((re) => re.test(line));
  if (i < 0) return false;
  if (i === 2) return v2PathOk(R_SDPUT.exec(line)[1]);
  return true;
}
export const parseReplyV2 = makeReplyParser(V2_PATH, v2PathOk);
const POLICY = { allow: isAllowedV2, parse: parseReplyV2 };

// A theme file path inside the folder -> its subfolder kind, or null when it is not a format-2 file.
const FILE_RE = [
  [/^theme\.json$/, 'theme.json'],
  [new RegExp('^screens/(' + ID + ')\\.json$'), 'screens'],
  [new RegExp('^sets/(' + ID + ')\\.json$'), 'sets'],
  [new RegExp('^art/(' + NAME + ')\\.art$'), 'art'],
  [new RegExp('^fonts/(' + NAME + ')\\.fnt$'), 'fonts'],
  [new RegExp('^video/(' + NAME + ')\\.vid$'), 'video'],
];
function kindOf(p) {
  for (const [re, k] of FILE_RE) { const m = re.exec(p); if (m) return m[1] === undefined || folderOk(m[1]) ? k : null; }
  return null;
}
const ORDER = ['screens', 'sets', 'art', 'fonts', 'video'];

// folder, files (Map path -> {bytes, size}) -> {steps: [{path, bytes}], deadlineMs: [ms per step], totalMs}.
// Subfolders first (screens, sets, art, fonts, video, each sorted), theme.json, then /themes/v2.txt = folder + "\n", so a
// theme is selected only after every file of it landed. Throws (naming the file) on anything the device would refuse.
export function planV2Install(folder, files) {
  if (!folderOk(folder)) {
    throw new Error('The folder name "' + String(folder) + '" is not one the device accepts. ' + limits.folderName.text + ' DOS device names (CON, NUL, COM1...) are refused too.');
  }
  const groups = { screens: [], sets: [], art: [], fonts: [], video: [] };
  let manifest = null;
  for (const [p, e] of files) {
    const k = kindOf(p);
    if (!k) throw new Error(p + ' is not a file a format-2 theme installs (theme.json, screens/<id>.json, sets/<id>.json, art/<name>.art, fonts/<name>.fnt, video/<name>.vid; ids and names lower case).');
    const b = e && e.bytes;
    if (!(b instanceof Uint8Array)) throw new Error(p + ' has no bytes.');
    if (e.size !== undefined && e.size !== b.length) throw new Error(p + ' is ' + e.size + ' bytes, more than the page read; it cannot be installed.');
    if (!b.length) throw new Error(p + ' is empty.');
    if (b.length > CAPS[k]) throw new Error(p + ' is ' + b.length + ' bytes; the device takes at most ' + CAPS[k] + '.');
    if (k === 'theme.json') manifest = b; else groups[k].push([p, b]);
  }
  if (!manifest) throw new Error('There is no theme.json to install.');
  const steps = [];
  for (const k of ORDER) for (const [p, b] of groups[k].sort((x, y) => (x[0] < y[0] ? -1 : 1))) steps.push({ path: '/themes/' + folder + '/' + p, bytes: b });
  steps.push({ path: '/themes/' + folder + '/theme.json', bytes: manifest });
  steps.push({ path: '/themes/v2.txt', bytes: new TextEncoder().encode(folder + '\n') });
  const deadlineMs = steps.map((s) => totalMsFor(s.bytes.length) - MARGIN_MS);
  return { steps, deadlineMs, totalMs: deadlineMs.reduce((a, b) => a + b, 0) };
}

// The folder field's first value: the theme name, lower case, other characters as '-', cut to 31.
export function defaultFolder(name) {
  let f = String(name || '').toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '').slice(0, 31).replace(/-+$/, '');
  if (!f) f = 'theme';
  return folderOk(f) ? f : (f + '-theme').slice(0, 31);
}

// The page's gate: the strict loader accepts these exact files and no screen is too slow (as Download), and the
// browser has Web Serial.
// With `files` (the Map the install would send) the plan must also pass: a file outside the format-2 set or over a cap
// disables the button, and `reason` says why. Without `files` only the gate above is checked.
export function installGate(result, serialOk, statuses = [], files = null) {
  if (serialOk !== true) return { ok: false, reason: '' };
  if (!result || !downloadGate(result, statuses).ok) return { ok: false, reason: '' };
  if (files) {
    try { planV2Install('theme', files); } catch (e) { return { ok: false, reason: (e && e.message) || String(e) }; }
  }
  return { ok: true, reason: '' };
}
export function canInstall(result, serialOk, statuses = [], files = null) {
  return installGate(result, serialOk, statuses, files).ok;
}

// What the page says when an install failed (not cancelled, not unplugged). e.existed / e.started come from installV2:
// the folder was already on the card, and at least one file upload began. Then the files written so far sit beside the
// old ones, and if /themes/v2.txt already names that folder the board would load that mixture.
export function installFailNote(e, { folder = '' } = {}) {
  const msg = (e && e.message) || String(e);
  if (e && e.existed && e.started) {
    return `Not installed: ${msg}. /themes/${folder} was on the card and some of its files are now new beside the old ones. If /themes/v2.txt already selects that folder, the old selection still points at it and its files may be mixed: install again before restarting the board.`;
  }
  return `Not installed: ${msg}. The theme was not selected.`;
}

// Install and select. opts: {folder, decide({folder}) -> true|'overwrite' to replace a folder already on the card
// (anything else cancels), onProgress({phase, file, n, of, sent, total, fileSent, fileSize}), signal, timeouts}.
// Returns {folder}; throws Cancelled when cancelled, or an Error (naming the file) when the device did not confirm.
// On any throw with an upload open, ABORT is sent first. /themes/v2.txt is written only after every other file.
export async function installV2(port, files, opts = {}) {
  const folder = opts.folder;
  const plan = planV2Install(folder, files);                // refused before the port is touched
  const s = new Session(port, { signal: opts.signal, timeouts: opts.timeouts }, POLICY);
  const total = plan.steps.reduce((t, x) => t + x.bytes.length, 0), of = plan.steps.length;
  let sent = 0, n = 0, file = null, fileSent = 0, fileSize = 0, hit;
  const progress = (phase) => {
    if (opts.onProgress) { try { opts.onProgress({ phase, file, n, of, sent, total, fileSent, fileSize }); } catch (e) { /* the caller's problem */ } }
  };
  try {
    if (s.signal && s.signal.aborted) throw new Cancelled();
    progress('connect');
    await s.settle(await s.drain());                        // the board may reset when the port opens (docs/lessons.md #8)
    progress('list');
    const ls = await s.listThemes();
    if (!ls.ok) throw new Error(ls.error);
    hit = ls.dirs.find((d) => d.toLowerCase() === folder.toLowerCase());   // FAT matches any case
    if (hit !== undefined) {
      if (typeof opts.decide !== 'function') throw new Error('/themes/' + hit + ' is already on the card, and nothing was asked about replacing it.');
      const yes = await s.ask(() => opts.decide({ folder: hit }));
      if (yes !== true && yes !== 'overwrite') throw new Cancelled();
    }
    for (let i = 0; i < of; i++) {
      const st = plan.steps[i];
      n = i + 1; file = st.path; fileSent = 0; fileSize = st.bytes.length;
      s.t.total = plan.deadlineMs[i];                       // this file's limit (and the timeout message)
      s.totalEnd = s.now() + plan.deadlineMs[i];
      progress('upload');
      await s.putFile(st.path, st.bytes, (k) => { sent += k; fileSent += k; progress('upload'); });
    }
    s.totalEnd = Infinity;
    file = null;
    progress('done');
    return { folder };
  } catch (e) {
    await s.abortUpload();                                  // sent even when cancelled
    const note = (x) => { x.existed = hit !== undefined; x.started = n > 0; return x; };
    if (e instanceof Cancelled) throw note(e);
    const msg = (e && e.message) || String(e);
    throw note(new Error(file && !msg.startsWith(file) ? file + ': ' + msg : msg));
  }
}
