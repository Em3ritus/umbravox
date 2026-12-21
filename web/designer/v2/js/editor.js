// Designer 2.0 stage (b2a): the editing model. The theme is its own JSON files; an edit changes one value or one array
// position in one screen file, reloads through the wasm bridge, and is undone when the device loader finds the theme worse
// than before. No DOM here, and no rule of the format: the page proposes a rect, the loader decides.
import { problemLine } from './bridge.js';
import { makeZip } from '../../js/zip.js';
import { capFor } from './files.js';
import { NEW_BLOCK, sourcesFor, freeSpot, insertIndex } from './newblock.js';
import { SUGGEST } from './props.js';

const UNDO_DEPTH = 100, DUP_OFFSET = 8;
const enc = new TextEncoder(), dec = new TextDecoder();

// One plain line from theme text: control characters become spaces, cut to n characters. (The page also uses textContent.)
const clip = (v, n) => String(v).replace(/[\u0000-\u001f\u007f]+/g, ' ').trim().slice(0, n);

// What to call a block in the list and on the canvas, from its own JSON: its type, then its words or its source.
function labelOf(it, copyOf) {
  if (!it) return 'block';
  if (it.include !== undefined) return clip(`set ${clip(it.include, 19)} #${copyOf}`, 60);
  const parts = [clip(it.type === undefined ? 'block' : it.type, 16)];
  if (typeof it.text === 'string' && it.text) parts.push(`"${clip(it.text, 18)}"`);
  else if (typeof it.label === 'string' && it.label) parts.push(`"${clip(it.label, 18)}"`);   // a button's caption
  else if (typeof it.source === 'string' && it.source) parts.push(clip(it.source, 24));
  if (it.type === 'group' && Array.isArray(it.blocks)) parts.push(`(${it.blocks.length} inside)`);
  return clip(parts.join(' '), 60);
}

export function createEditor(entries, v2) {
  const files = new Map(entries);                    // path -> {bytes, size}; replaced entry by entry, never mutated
  let result = v2.load(files);
  const undoStack = [], redoStack = [];              // {changes: [{path, before, after}]}: the files' bytes before and after one edit (null = absent)
  const tapCache = new Map();                        // `${screen}:${k}:${key}` -> options; cleared by any edit, undo or redo
  let drag = null;                                   // {path, before} while a drag is open

  const textOf = (p) => dec.decode(files.get(p).bytes);
  const bytesOf = (p) => (files.has(p) ? files.get(p).bytes : null);
  // Store bytes (or remove the file for null). Like a loaded file, bytes past the path's cap (files.js capFor) are not kept; size is the real length.
  const setBytes = (p, b) => { if (b === null) files.delete(p); else { const cap = capFor(p); files.set(p, { bytes: b.length > cap ? b.subarray(0, cap) : b, size: b.length }); } };
  const sameBytes = (a, b) => a === b || (!!a && !!b && a.length === b.length && a.every((v, i) => v === b[i]));
  const record = (changes) => { undoStack.push({ changes }); if (undoStack.length > UNDO_DEPTH) undoStack.shift(); };
  const reload = () => { result = v2.load(files); };
  const screenPath = (screen) => (result.screens[screen] ? `screens/${result.screens[screen].id}.json` : null);

  // The place of each block of set `id`, in the order the loader copies them into a screen: every top-level block, and a
  // group's children straight after it. null when the set file cannot be read.
  function setWalk(id) {
    const p = `sets/${id}.json`;
    if (!files.has(p)) return null;
    let o = null;
    try { o = JSON.parse(textOf(p)); } catch { return null; }
    if (!o || !Array.isArray(o.blocks)) return null;
    const walk = [];
    o.blocks.forEach((t, item) => {
      walk.push({ item, child: -1 });
      if (t && typeof t === 'object' && t.type === 'group' && Array.isArray(t.blocks)) t.blocks.forEach((_, child) => walk.push({ item, child }));
    });
    return walk;
  }

  function blocks(screen) {
    const p = screenPath(screen);
    if (!p || !result.drawable) return [];
    let file = null;
    try { file = JSON.parse(textOf(p)); } catch { /* an unreadable file: its blocks are all locked below */ }
    const rows = v2.blocks(screen);
    const total = new Map();                         // include item -> how many copy rows the loader made from it
    for (const b of rows) total.set(b.item, (total.get(b.item) || 0) + 1);
    const walks = new Map();                         // set id -> setWalk
    const copies = new Map();                        // include item -> how many of its copies came so far
    return rows.map((b) => {
      const top = file && b.item >= 0 && Array.isArray(file.blocks) ? file.blocks[b.item] : null;
      const it = top && b.child >= 0 && Array.isArray(top.blocks) ? top.blocks[b.child] : top;
      const isCopy = !!top && top.include !== undefined;
      const n = isCopy ? (copies.set(b.item, (copies.get(b.item) || 0) + 1), copies.get(b.item)) : 0;
      const row = { ...b, path: p, locked: !top, label: labelOf(it, n), set: null, setAt: null };
      if (!isCopy) return row;
      const id = top.include;
      row.set = typeof id === 'string' ? id : null;
      if (!walks.has(id)) walks.set(id, typeof id === 'string' ? setWalk(id) : null);
      const walk = walks.get(id);
      if (walk && walk.length === total.get(b.item)) {
        row.setAt = walk[n - 1];
        const so = readJson(`sets/${id}.json`), st = so && Array.isArray(so.blocks) ? so.blocks[row.setAt.item] : null;
        const sit = st && row.setAt.child >= 0 && Array.isArray(st.blocks) ? st.blocks[row.setAt.child] : st;
        const tail = ` (set ${clip(id, 15)})`;
        row.label = clip(labelOf(sit, 0), 60 - tail.length) + tail;
      } else {
        row.locked = true;
        row.lockReason = `the set ${clip(id, 15)} has problems: fix it in the JSON view`;
      }
      return row;
    });
  }

  // The `engine` the screen's file names (a set file has none): what the panel's suggestions depend on.
  function screenEngine(screen) {
    const p = screenPath(screen), o = p ? readJson(p) : null;
    return o && typeof o.engine === 'string' ? o.engine : undefined;
  }

  // The block's JSON object, its array and index, and the group holding it (JSON rects of a child are relative to its group).
  function locate(o, b) {
    const top = o.blocks[b.item];
    if (b.child >= 0) return { arr: top.blocks, idx: b.child, owner: top };
    return { arr: o.blocks, idx: b.item, owner: null };
  }

  // Store `after` (bytes, or null to remove) in `path` and reload; if the loader finds the theme worse than before, put the
  // old bytes back. Returns {ok, reason, changed}. `rec` false (inside a drag) pushes no undo step.
  function trial(path, after, rec) { return trialMulti([{ path, after }], rec); }

  // The same for several files at once (a picture and the theme.json list that names it): one judgement, one undo step.
  // `allow(problem)` true marks a problem that does not count as new (a screen not yet linked from anywhere).
  // The judgement, shared by trialMulti and probe: store the changes, reload, and say whether the loader finds the theme worse.
  // Leaves the new files in place; the caller commits (records) or restores. Returns {worse, reason, befores}.
  function judge(list, allow) {
    const befores = list.map((c) => bytesOf(c.path));
    const prev = result, prevLines = new Set(prev.problems.map(problemLine));
    list.forEach((c) => setBytes(c.path, c.after));
    reload();
    // Worse = the loader now lists a problem it did not list before (a swap of one problem for another counts), or the
    // theme is no longer drawable or accepted. When the list is capped (more) an added problem past the cap is not visible.
    const fresh = result.problems.find((p) => !prevLines.has(problemLine(p)) && !(allow && allow(p)));
    const okNow = result.ok || (!!allow && result.drawable && !result.more && result.problems.length > 0 && result.problems.every(allow));
    const worse = !result.drawable || (prev.ok && !okNow) || (!prev.ok && (!!fresh || (result.more && !prev.more)));
    return { worse, reason: worse ? (fresh ? problemLine(fresh) : result.why) : '', befores };
  }
  const restore = (list, befores) => { list.forEach((c, i) => setBytes(c.path, befores[i])); reload(); };

  function trialMulti(list, rec, allow) {
    const j = judge(list, allow);
    if (j.worse) {
      restore(list, j.befores);
      return { ok: false, reason: j.reason, changed: false };
    }
    if (rec && !drag) record(list.map((c, i) => ({ path: c.path, before: j.befores[i], after: bytesOf(c.path) })));
    else if (drag && !drag.path) drag.path = list[0].path, drag.before = j.befores[0];
    redoStack.length = 0; tapCache.clear();
    return { ok: true, reason: '', changed: true };
  }

  // The same judgement as trialMulti, then always put everything back: files, the loaded result, no undo step, redo and
  // an open drag untouched. {ok, reason}: would the loader take these changes?
  function probe(list, allow) {
    const j = judge(list, allow);
    restore(list, j.befores);
    return { ok: !j.worse, reason: j.reason };
  }

  // Apply one edit to the screen file `path` (mutate gets the parsed object). Returns {ok, reason, changed}. A refused
  // result is undone; `rec` false (inside a drag) pushes no undo step.
  function apply(path, mutate, rec = true) {
    const before = textOf(path);
    let o;
    try { o = JSON.parse(before); } catch { return { ok: false, reason: `${path} is not valid JSON`, changed: false }; }
    if (!o || !Array.isArray(o.blocks)) return { ok: false, reason: `${path} has no blocks list`, changed: false };
    const sig = JSON.stringify(o);
    try { mutate(o); } catch (e) { return { ok: false, reason: e.message, changed: false }; }
    if (JSON.stringify(o) === sig) return { ok: true, reason: '', changed: false };       // nothing changed in meaning: no edit, no undo step
    return trial(path, enc.encode(JSON.stringify(o, null, 2) + '\n'), rec);
  }

  // Resolve (screen, k) to its block; locked or missing blocks answer with an error Edit instead.
  function pick(screen, k) {
    const b = blocks(screen)[k];
    if (!b) return { err: { ok: false, reason: 'no such block' } };
    try { JSON.parse(textOf(b.path)); } catch { return { err: { ok: false, reason: `${b.path} is not valid JSON` } }; }
    if (b.locked) return { err: { ok: false, reason: b.lockReason || 'this block cannot be edited here' } };
    if (b.setAt) return { b: { ...b, item: b.setAt.item, child: b.setAt.child }, path: `sets/${b.set}.json` };   // a set copy: edit the set file
    return { b, path: b.path };
  }

  // A seal is square (the loader refuses otherwise): the side that changed wins (both: the larger), and a west or north drag keeps the
  // far edge where it was.
  function squareSeal(old, r) {
    if (r[2] === r[3]) return r;
    const side = r[2] !== old[2] && r[3] === old[3] ? r[2] : r[3] !== old[3] && r[2] === old[2] ? r[3] : Math.max(r[2], r[3]);
    return [r[0] !== old[0] ? old[0] + old[2] - side : r[0], r[1] !== old[1] ? old[1] + old[3] - side : r[1], side, side];
  }

  function setRect(screen, k, rect) {
    if (!Array.isArray(rect) || rect.length !== 4 || !rect.every(Number.isInteger)) return { ok: false, reason: 'a rect is four whole numbers' };
    const p = pick(screen, k);
    if (p.err) return p.err;
    const g = p.b.group >= 0 ? blocks(screen)[p.b.group] : null;
    const rel = g ? [rect[0] - g.x, rect[1] - g.y, rect[2], rect[3]] : rect;
    return apply(p.path, (o) => {
      const t = locate(o, p.b), it = t.arr[t.idx];
      // An alert block's placed words are in the frame of its rect (2.0 alerts, layer 2): they move with its corner.
      if (it.type === 'alert' && isWords(it.words) && Array.isArray(it.rect) && it.rect.length === 4) shiftWords(it.words, rel[0] - it.rect[0], rel[1] - it.rect[1]);
      it.rect = (it.type === 'seal' && Array.isArray(it.rect) && it.rect.length === 4) ? squareSeal(it.rect, rel) : rel;
    });
  }

  // ---- 2.0 alerts, layer 2: an alert block's placed words (docs/v2/format.md "The alert block") ----
  // Each line's rect is in the same frame as the block's own rect (the screen's, or its group's for a group child); the page's
  // stage is the screen's, so `off` is what turns one into the other (the block's absolute place minus its JSON rect's).
  const isWords = (w) => !!w && typeof w === 'object' && !Array.isArray(w);
  function shiftWords(w, dx, dy) {
    if (!dx && !dy) return;
    for (const l of Object.values(w)) if (l && Array.isArray(l.rect) && l.rect.length === 4) l.rect = [l.rect[0] + dx, l.rect[1] + dy, l.rect[2], l.rect[3]];
  }
  // The alert block (screen, k)'s words: {lines: [{line, rect (the stage's), font, plate}], off: [dx, dy], rect: the block's JSON rect}
  // or {err}. lines is [] when the block has no words.
  function wordsOf(screen, k) {
    const p = pick(screen, k);
    if (p.err) return { err: p.err.reason };
    const o = readJson(p.path), t = o && Array.isArray(o.blocks) ? locate(o, p.b) : null, it = t ? t.arr[t.idx] : null;
    if (!it || it.type !== 'alert') return { err: 'not an alert block' };
    const b = blocks(screen)[k], r = Array.isArray(it.rect) ? it.rect : [b.x, b.y, b.w, b.h];
    const off = [b.x - r[0], b.y - r[1]];
    const lines = isWords(it.words) ? Object.entries(it.words).filter(([, l]) => l && Array.isArray(l.rect) && l.rect.length === 4)
      .map(([line, l]) => ({ line, rect: [l.rect[0] + off[0], l.rect[1] + off[1], l.rect[2], l.rect[3]], font: typeof l.font === 'string' ? l.font : '', plate: l.plate === true })) : [];
    return { lines, off, rect: r, video: typeof it.video === 'string' };
  }
  // One edit of line `line` of the block's words: fn(lineObject, words), judged by the loader as any edit.
  function wordEdit(screen, k, line, fn) {
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => {
      const t = locate(o, p.b), it = t.arr[t.idx];
      if (!it || it.type !== 'alert' || !isWords(it.words) || !isWords(it.words[line])) throw new Error(`no ${line} line`);
      fn(it.words[line], it.words);
    });
  }
  // rect: on the stage (absolute), as the canvas gives it.
  function setWordRect(screen, k, line, rect) {
    if (!Array.isArray(rect) || rect.length !== 4 || !rect.every(Number.isInteger)) return fail('a rect is four whole numbers');
    const w = wordsOf(screen, k);
    if (w.err) return fail(w.err);
    return wordEdit(screen, k, line, (l) => { l.rect = [rect[0] - w.off[0], rect[1] - w.off[1], rect[2], rect[3]]; });
  }
  // font: a font file name ('' or undefined: the 5x7); plate: true or false (false removes the key).
  const setWordFont = (screen, k, line, font) => wordEdit(screen, k, line, (l) => { if (font) l.font = font; else delete l.font; });
  const setWordPlate = (screen, k, line, on) => wordEdit(screen, k, line, (l) => { if (on) l.plate = true; else delete l.plate; });
  // Several keys of one block in one edit (value undefined removes the key): a source switch takes rite, clip and video together.
  // No value, or an `inks` with no ink in it: the key is left out of the theme (never written as {}).
  const isNone = (key, v) => v === undefined || (key === 'inks' && v !== null && typeof v === 'object' && !Array.isArray(v) && Object.keys(v).length === 0);

  function setKeys(screen, k, kv) {
    if ('type' in kv || 'rect' in kv) return fail('the type and the rect are not set here');
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => { const t = locate(o, p.b), it = t.arr[t.idx]; for (const [key, v] of Object.entries(kv)) { if (isNone(key, v)) delete it[key]; else it[key] = v; } });
  }

  function move(screen, k, dir) {
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => {
      const t = locate(o, p.b), to = t.idx + (dir < 0 ? -1 : 1);
      if (to < 0 || to >= t.arr.length) return;
      [t.arr[t.idx], t.arr[to]] = [t.arr[to], t.arr[t.idx]];
    });
  }

  function remove(screen, k) {
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => { const t = locate(o, p.b); t.arr.splice(t.idx, 1); });
  }

  function duplicate(screen, k) {
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => {
      const t = locate(o, p.b), copy = JSON.parse(JSON.stringify(t.arr[t.idx]));
      if (Array.isArray(copy.rect)) for (const i of [0, 1]) copy.rect[i] = Math.round((copy.rect[i] + DUP_OFFSET) / 4) * 4;   // offset, then onto the 4 px grid
      t.arr.splice(t.idx + 1, 0, copy);
    });
  }

  // What a block's on_tap / on_hold may be set to: every candidate (go:<screen>, back, menu, the rest of SUGGEST.action) is
  // applied the way setKey applies it, to a parsed copy, and judged by probe; only what the loader takes is returned.
  // [{action, group: 'go'|'move'|'screen'}], in that order. A locked or missing block answers []. Cached until the next edit.
  function tapOptions(screen, k, key) {
    const ck = `${screen}:${k}:${key}`;
    if (tapCache.has(ck)) return tapCache.get(ck);
    const p = pick(screen, k);
    let out = [];
    if (!p.err) {
      let base = null;
      try { base = JSON.parse(textOf(p.path)); } catch { /* pick checked it */ }
      if (base && Array.isArray(base.blocks)) {
        const cands = [
          ...result.screens.filter((s) => s.id !== 'detail').map((s) => ({ action: `go:${s.id}`, group: 'go' })),
          { action: 'back', group: 'move' }, { action: 'menu', group: 'move' },
          ...SUGGEST.action.filter((a) => a !== 'back' && a !== 'menu').map((a) => ({ action: a, group: 'screen' })),
        ];
        out = cands.filter((c) => {
          const o = JSON.parse(JSON.stringify(base));
          try { const t = locate(o, p.b); t.arr[t.idx][key] = c.action; } catch { return false; }
          return probe([{ path: p.path, after: fmt(o) }]).ok;
        });
      }
    }
    tapCache.set(ck, out);
    return out;
  }

  function setKey(screen, k, key, value) {
    if (key === 'type' || key === 'rect') return { ok: false, reason: key === 'rect' ? 'the rect is set by moving or resizing' : 'a block\'s type cannot change' };
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => { const it = locate(o, p.b); if (isNone(key, value)) delete it.arr[it.idx][key]; else it.arr[it.idx][key] = value; });
  }

  // Raw text of an existing theme .json file, stored as typed.
  function setFile(path, str) {
    if (!/^(theme\.json|(screens|sets)\/[^/]+\.json)$/.test(path) || !files.has(path)) return { ok: false, reason: `${path} is not a theme file`, changed: false };
    try { JSON.parse(str); } catch (e) { return { ok: false, reason: e.message, changed: false }; }
    if (str === textOf(path)) return { ok: true, reason: '', changed: false };
    return trial(path, enc.encode(str), true);
  }

  // The device's file-name rule for pictures, fonts and (2.0 alerts, layer 2) videos (docs/v2/format.md).
  const assetName = (p) => /^art\/[a-z0-9_-]{1,19}\.art$/.test(p) || /^fonts\/[a-z0-9_-]{1,19}\.fnt$/.test(p) || /^video\/[a-z0-9_-]{1,19}\.vid$/.test(p);
  function putGate(path, bytes) {
    if (!assetName(path)) return { ok: false, reason: `${path}: pictures are art/<a-z0-9_->.art, fonts fonts/<a-z0-9_->.fnt, videos video/<a-z0-9_->.vid (1-19 characters)`, changed: false };
    if (!(bytes instanceof Uint8Array)) return { ok: false, reason: 'no bytes', changed: false };
    return null;
  }
  function putFile(path, bytes) {
    const g = putGate(path, bytes);
    if (g) return g;
    if (sameBytes(bytesOf(path), bytes)) return { ok: true, reason: '', changed: false };
    return trial(path, bytes, true);
  }
  function removeFile(path) {
    if (!assetName(path)) return { ok: false, reason: `${path} is not a picture, font or video`, changed: false };
    if (!files.has(path)) return { ok: false, reason: `${path} is not in the theme`, changed: false };
    return trial(path, null, true);
  }

  // A picture or font and its name in theme.json's `art` / `fonts` list, changed together (the loader refuses a listed file
  // that is absent and a block naming an unlisted one). A used picture cannot be removed: the loader refuses, all reverts.
  function assetChange(path, bytes, adding) {
    const dir = path.slice(0, path.indexOf('/')), kind = dir === 'video' ? 'videos' : dir, name = path.slice(dir.length + 1);   // theme.json's list: art, fonts, videos
    let o;
    try { o = JSON.parse(textOf('theme.json')); } catch { return { ok: false, reason: 'theme.json is not valid JSON', changed: false }; }
    if (!o || typeof o !== 'object' || Array.isArray(o)) return { ok: false, reason: 'theme.json is not an object', changed: false };
    const list = Array.isArray(o[kind]) ? o[kind] : [];
    const had = list.includes(name);
    const list2 = adding ? (had ? list : [...list, name]) : list.filter((x) => x !== name);
    const changes = sameBytes(bytesOf(path), bytes) ? [] : [{ path, after: bytes }];
    if (list2.length !== list.length) {
      if (list2.length) o[kind] = list2; else delete o[kind];
      changes.push({ path: 'theme.json', after: enc.encode(JSON.stringify(o, null, 2) + '\n') });
    }
    if (!changes.length) return { ok: true, reason: '', changed: false };
    return trialMulti(changes, true);
  }
  function addAsset(path, bytes) {
    const r = putGate(path, bytes);
    if (r) return r;
    return assetChange(path, bytes, true);
  }
  function removeAsset(path) {
    if (!assetName(path)) return { ok: false, reason: `${path} is not a picture, font or video`, changed: false };
    if (!files.has(path)) return { ok: false, reason: `${path} is not in the theme`, changed: false };
    return assetChange(path, null, false);
  }

  // ---- screens: whole files in the manifest (docs/v2/format.md) ----
  const MAX_OWN = 21, ID_OK = /^[a-z0-9_]{1,15}$/;
  const fmt = (o) => enc.encode(JSON.stringify(o, null, 2) + '\n');
  const fail = (reason) => ({ ok: false, reason, changed: false });
  const readJson = (p) => { try { return JSON.parse(textOf(p)); } catch { return null; } };
  const ids = () => result.screens.map((s) => s.id);
  const plainCount = () => ids().filter((id) => { const o = files.has(`screens/${id}.json`) && readJson(`screens/${id}.json`); return o && o.engine === undefined; }).length;
  const isPlain = (screen) => { const p = screenPath(screen); const o = p && files.has(p) ? readJson(p) : null; return !!o && typeof o === 'object' && o.engine === undefined; };
  const unlinked = (id) => (p) => p.file === `screens/${id}.json` && /cannot be reached/.test(p.reason);
  const idProblem = (id, taken) => {
    if (typeof id !== 'string' || !ID_OK.test(id)) return 'a screen name is 1 to 15 characters: a-z, 0-9 and _';
    if (taken.includes(id)) return `there is already a screen "${id}"`;
    return null;
  };
  function manifest() { const m = readJson('theme.json'); return m && typeof m === 'object' && !Array.isArray(m) && Array.isArray(m.screens) ? m : null; }
  function guardPlain(screen, verb) {
    const s = result.screens[screen];
    if (!s) return 'no such screen';
    if (!isPlain(screen)) return `${s.id} is a device screen: it can be rebuilt, not ${verb}`;
    return null;
  }
  function addFile(id, content) {
    const m = manifest();
    if (!m) return fail('theme.json is not a usable manifest');
    const bad = idProblem(id, m.screens);
    if (bad) return fail(bad);
    if (plainCount() >= MAX_OWN) return fail(`at most ${MAX_OWN} screens of your own`);
    m.screens = [...m.screens, id];
    const r = trialMulti([{ path: `screens/${id}.json`, after: fmt(content) }, { path: 'theme.json', after: fmt(m) }], true, unlinked(id));
    return r.ok ? { ...r, screen: ids().indexOf(id) } : r;
  }
  function addScreen(id) {
    const m = manifest();
    const title = { type: 'text', rect: [8, 0, 388, 44], text: String(id).toUpperCase().slice(0, 31) };
    const withBar = !!m && Array.isArray(m.sets) && m.sets.includes('bar');
    return addFile(id, { blocks: withBar ? [{ include: 'bar' }, title] : [title] });
  }
  function duplicateScreen(screen, id) {
    const g = guardPlain(screen, 'duplicated');
    if (g) return fail(g);
    const o = readJson(screenPath(screen));
    if (!o) return fail(`${screenPath(screen)} is not valid JSON`);
    return addFile(id, o);
  }

  // Every on_tap / on_hold equal to `from` anywhere in a parsed file: replaced with `to`; returns [top-level block index].
  function retarget(o, from, to) {
    const hits = [];
    const walkNode = (n, top) => {
      if (Array.isArray(n)) { n.forEach((x, i) => walkNode(x, top === null && n === o.blocks ? i : top)); return; }
      if (!n || typeof n !== 'object') return;
      for (const k of ['on_tap', 'on_hold']) if (n[k] === from) { n[k] = to; hits.push(top === null ? -1 : top); }
      for (const v of Object.values(n)) walkNode(v, top);
    };
    walkNode(o, null);
    return hits;
  }
  const themeJsonFiles = () => [...files.keys()].filter((p) => /^(screens|sets)\/[^/]+\.json$/.test(p));

  function renameScreen(screen, id) {
    const g = guardPlain(screen, 'renamed');
    if (g) return fail(g);
    const m = manifest(), old = result.screens[screen].id;
    if (!m) return fail('theme.json is not a usable manifest');
    const bad = idProblem(id, m.screens);
    if (bad) return fail(bad);
    const list = [];
    for (const p of themeJsonFiles()) {
      const o = readJson(p);
      if (!o) continue;
      const hits = retarget(o, `go:${old}`, `go:${id}`);
      if (p === `screens/${old}.json`) { list.push({ path: p, after: null }, { path: `screens/${id}.json`, after: fmt(o) }); } else if (hits.length) list.push({ path: p, after: fmt(o) });
    }
    m.screens = m.screens.map((x) => (x === old ? id : x));
    if (m.start === old) m.start = id;
    if (m.menu === old) m.menu = id;
    list.push({ path: 'theme.json', after: fmt(m) });
    return trialMulti(list, true, result.problems.some(unlinked(old)) ? unlinked(id) : undefined);   // an unlinked screen stays unlinked under its new name
  }

  // ---- sets: blocks shared by several screens, kept in sets/<id>.json and listed in theme.json "sets" ----
  const setIds = () => { const m = readJson('theme.json'); return m && Array.isArray(m.sets) ? m.sets.filter((x) => typeof x === 'string') : []; };
  const setUsers = (id) => result.screens.map((s) => s.id).filter((sid) => {
    const o = files.has(`screens/${sid}.json`) ? readJson(`screens/${sid}.json`) : null;
    return !!o && Array.isArray(o.blocks) && o.blocks.some((t) => t && typeof t === 'object' && t.include === id);
  });

  function makeSet(screen, ks, id) {
    const p = screenPath(screen), rows = blocks(screen), refuse = 'pick whole blocks on this screen';
    if (!p || !Array.isArray(ks) || !ks.length) return fail(refuse);
    if (typeof id !== 'string' || !ID_OK.test(id)) return fail('a set name is 1 to 15 characters: a-z, 0-9 and _');
    const m = readJson('theme.json');
    if (!m || typeof m !== 'object' || Array.isArray(m)) return fail('theme.json is not a usable manifest');
    const listed = Array.isArray(m.sets) ? m.sets : [];
    if (listed.includes(id) || files.has(`sets/${id}.json`)) return fail(`there is already a set "${id}"`);
    const items = new Set();
    for (const k of ks) {
      const b = Number.isInteger(k) ? rows[k] : null;
      if (!b || b.child >= 0 || b.set !== null || b.locked || b.item < 0) return fail(refuse);
      items.add(b.item);
    }
    const o = readJson(p);
    if (!o || !Array.isArray(o.blocks)) return fail(`${p} is not a usable screen file`);
    const order = [...items].sort((x, y) => x - y);
    if (!order.every((i) => o.blocks[i] && typeof o.blocks[i] === 'object' && o.blocks[i].include === undefined)) return fail(refuse);
    const chosen = order.map((i) => JSON.parse(JSON.stringify(o.blocks[i])));
    const kept = [];
    o.blocks.forEach((t, i) => { if (i === order[0]) kept.push({ include: id }); else if (!items.has(i)) kept.push(t); });
    o.blocks = kept;
    m.sets = [...listed, id];
    return trialMulti([{ path: `sets/${id}.json`, after: fmt({ blocks: chosen }) }, { path: p, after: fmt(o) }, { path: 'theme.json', after: fmt(m) }], true);
  }

  function includeSet(screen, id) {
    const p = screenPath(screen);
    if (!p || !files.has(p)) return fail('no such screen');
    if (!setIds().includes(id)) return fail(`there is no set "${id}"`);
    return apply(p, (o) => { o.blocks.splice(insertIndex(o.blocks, 'include'), 0, { include: id }); });   // before the alert block
  }

  function detach(screen, k) {
    const b = blocks(screen)[k];
    if (!b) return fail('no such block');
    if (b.set === null) return fail('this block is not from a set');
    const s = readJson(`sets/${b.set}.json`);
    if (!s || !Array.isArray(s.blocks)) return fail(`the set ${b.set} has problems: fix it in the JSON view`);
    return apply(b.path, (o) => { o.blocks.splice(b.item, 1, ...JSON.parse(JSON.stringify(s.blocks))); });
  }

  function deleteScreen(screen) {
    const g = guardPlain(screen, 'deleted');
    if (g) return { ...fail(g), retargeted: [] };
    const m = manifest(), old = result.screens[screen].id;
    if (!m) return { ...fail('theme.json is not a usable manifest'), retargeted: [] };
    if (m.start === old) return { ...fail('make another screen the start screen first'), retargeted: [] };
    if (m.menu === old) return { ...fail('make another screen the menu screen first'), retargeted: [] };
    const list = [{ path: `screens/${old}.json`, after: null }], retargeted = [];
    for (const p of themeJsonFiles()) {
      if (p === `screens/${old}.json`) continue;
      const o = readJson(p);
      if (!o) continue;
      const hits = [...retarget(o, `go:${old}`, 'back')];
      if (hits.length) { list.push({ path: p, after: fmt(o) }); for (const item of hits) retargeted.push({ path: p, item }); }
    }
    m.screens = m.screens.filter((x) => x !== old);
    list.push({ path: 'theme.json', after: fmt(m) });
    return { ...trialMulti(list, true), retargeted };
  }

  function setManifestKey(screen, key) {
    const s = result.screens[screen], m = manifest();
    if (!s) return fail('no such screen');
    if (!m) return fail('theme.json is not a usable manifest');
    if (m[key] === s.id) return { ok: true, reason: '', changed: false };
    m[key] = s.id;
    return trialMulti([{ path: 'theme.json', after: fmt(m) }], true);
  }
  const setStart = (screen) => setManifestKey(screen, 'start');
  const setMenu = (screen) => setManifestKey(screen, 'menu');
  function setScreenBg(screen, colour) {
    const p = screenPath(screen);
    if (!p || !files.has(p)) return fail('no such screen');
    return apply(p, (o) => { if (colour === undefined) delete o.bg; else o.bg = colour; });
  }

  // ---- the block palette: a new block of `type` at a free spot; the loader decides if it fits ----
  const artSize = (name) => {                        // the picture's own size from its header, else the default
    const e = files.get(`art/${name}`);
    return e && e.bytes.length >= 10 ? [e.bytes[6] | (e.bytes[7] << 8), e.bytes[8] | (e.bytes[9] << 8)] : null;
  };
  // The candidates to try for a new block: [{block: the JSON object, w, h}]; or {err} when it cannot even be tried.
  function candidates(screen, type) {
    const base = NEW_BLOCK[type], p = screenPath(screen);
    if (!base || !p || !files.has(p)) return { err: 'no such screen or block type' };
    const { w, h, at: fixed, ...keys } = base;
    let cw = w, ch = h;
    let list = [keys];
    if (type === 'picture') {
      const m = manifest(), name = m && Array.isArray(m.art) ? m.art.find((x) => typeof x === 'string') : undefined;
      if (name === undefined) return { err: 'import a picture first' };
      const sz = artSize(name);
      if (sz && sz[0] > 0 && sz[1] > 0) [cw, ch] = sz;
      list = [{ art: name }];
    } else if (sourcesFor(type).length) {
      list = sourcesFor(type).map((source) => ({ ...keys, source }));
    }
    return { p, w: cw, h: ch, list, fixed };
  }
  // Try the candidates through `run(path, blockObject)` -> {ok, reason}; the first accepted wins, else the first reason.
  function tryCandidates(screen, type, run) {
    const c = candidates(screen, type);
    if (c.err) return { ok: false, reason: c.err };
    const o = readJson(c.p);
    if (!o || !Array.isArray(o.blocks)) return { ok: false, reason: `${c.p} is not a usable screen file` };
    const taken = blocks(screen).map((b) => ({ x: b.x, y: b.y, w: b.w, h: b.h }));
    // The free spot first; an engine screen's body starts at 8, 52, so a block the loader refuses there is tried from that corner.
    const spots = c.fixed ? [c.fixed] : [freeSpot(c.w, c.h, taken), freeSpot(c.w, c.h, taken, [8, 52])];
    if (spots.length > 1 && spots[1][0] === spots[0][0] && spots[1][1] === spots[0][1]) spots.pop();
    let first = null;
    for (const keys of c.list) {
      for (const at of spots) {
        const o2 = JSON.parse(JSON.stringify(o));
        const item = insertIndex(o2.blocks, type);   // before the alert block, so nothing covers it
        o2.blocks.splice(item, 0, { type, rect: [at[0], at[1], c.w, c.h], ...keys });
        const r = run(c.p, o2);
        if (r.ok) return { ...r, item };
        if (first === null) first = r.reason;
      }
    }
    return { ok: false, reason: first === null ? 'nothing to try' : first };
  }
  function canAdd(screen, type) {
    const r = tryCandidates(screen, type, (p, o) => probe([{ path: p, after: fmt(o) }]));
    return { ok: r.ok, reason: r.ok ? '' : r.reason };
  }
  function addBlock(screen, type) {
    const r = tryCandidates(screen, type, (p, o) => trialMulti([{ path: p, after: fmt(o) }], true));
    if (!r.ok) return { ok: false, reason: r.reason, changed: false };
    const k = blocks(screen).findIndex((b) => b.item === r.item && b.child < 0 && !(b.group >= 0));
    return { ok: true, reason: '', changed: true, k };
  }

  // ---- a list block's row template: its `rows` cells (docs/v2/format.md "Lists") ----
  const CELL_ADD = ['text', 'box', 'frame', 'meter'];
  // The list block (screen, k): {p, o, t} (pick, its file object, its place) or {err: Edit}. `o` is a parsed copy.
  function listOf(screen, k) {
    const p = pick(screen, k);
    if (p.err) return p;
    const o = readJson(p.path);
    if (!o || !Array.isArray(o.blocks)) return { err: fail(`${p.path} is not a usable screen file`) };
    const t = locate(o, p.b), it = t.arr[t.idx];
    if (!it || it.type !== 'list') return { err: fail('not a list') };
    return { p, o, t, it };
  }
  // The row: {w, h, cells: [{c, kind, rect, label}], fields} or {err: string}.
  function rowOf(screen, k) {
    const l = listOf(screen, k);
    if (l.err) return { err: l.err.reason };
    const b = blocks(screen)[k];
    if (typeof l.it.row_h !== 'number') return { err: 'set row_h first' };
    const cells = (Array.isArray(l.it.rows) ? l.it.rows : []).map((c, i) => {
      const kind = c && typeof c.kind === 'string' ? c.kind : '?';
      return { c: i, kind, rect: c && Array.isArray(c.rect) ? c.rect : [0, 0, 0, 0], label: clip(c && typeof c.field === 'string' && c.field ? `${kind} ${c.field}` : kind, 40) };
    });
    return { w: b.w, h: l.it.row_h, cells, fields: v2.listFields(screen, k) };
  }
  // One edit of cell c: fn(cell, rows) on a parsed copy of the list's file, judged and recorded by apply.
  function cellEdit(screen, k, c, fn) {
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => {
      const it = locate(o, p.b); const li = it.arr[it.idx];
      if (!li || li.type !== 'list') throw new Error('not a list');
      if (!Array.isArray(li.rows) || !li.rows[c] || typeof li.rows[c] !== 'object') throw new Error('no such cell');
      fn(li.rows[c], li.rows, li);
    });
  }
  const setCellRect = (screen, k, c, rect) => (!Array.isArray(rect) || rect.length !== 4 || !rect.every(Number.isInteger))
    ? fail('a rect is four whole numbers') : cellEdit(screen, k, c, (cell) => { cell.rect = rect; });
  function setCellKey(screen, k, c, key, value) {
    if (key === 'kind' || key === 'rect') return fail(key === 'rect' ? 'the rect is set by moving or resizing' : 'a cell\'s kind cannot change');
    return cellEdit(screen, k, c, (cell) => { if (value === undefined) delete cell[key]; else cell[key] = value; });
  }
  function moveCell(screen, k, c, dir) {
    return cellEdit(screen, k, c, (_, rs) => {
      const to = c + (dir < 0 ? -1 : 1);
      if (to < 0 || to >= rs.length) return;
      [rs[c], rs[to]] = [rs[to], rs[c]];
    });
  }
  const removeCell = (screen, k, c) => cellEdit(screen, k, c, (_, rs) => { rs.splice(c, 1); });
  const duplicateCell = (screen, k, c) => cellEdit(screen, k, c, (cell, rs) => { rs.splice(c + 1, 0, JSON.parse(JSON.stringify(cell))); });
  // Try each candidate cell through run(path, fileObject) -> {ok, reason}; the first accepted wins, else the first reason.
  function tryCells(screen, k, kind, run) {
    if (!CELL_ADD.includes(kind)) return { ok: false, reason: 'no such cell kind' };
    const r = rowOf(screen, k);
    if (r.err) return { ok: false, reason: r.err };
    const l = listOf(screen, k);
    const w = Math.min(r.w, 80), h = Math.min(r.h, 16);
    let at = freeSpot(w, h, r.cells.map((c) => ({ x: c.rect[0], y: c.rect[1], w: c.rect[2], h: c.rect[3] })), [0, 0], [r.w, r.h]);
    if (at[0] + w > r.w || at[1] + h > r.h) at = [0, 0];     // no free spot in the row (freeSpot's fallback is the panel's): overlap at the corner
    const fieldKind = kind === 'text' || kind === 'meter';
    const cands = fieldKind ? r.fields.map((field) => ({ kind, rect: [at[0], at[1], w, h], field })) : [{ kind, rect: [at[0], at[1], w, h] }];
    if (!cands.length) cands.push({ kind, rect: [at[0], at[1], w, h] });
    let first = null;
    for (const cand of cands) {
      const o2 = JSON.parse(JSON.stringify(l.o)), t = locate(o2, l.p.b), li = t.arr[t.idx];
      if (!Array.isArray(li.rows)) li.rows = [];
      li.rows.push(cand);
      const res = run(l.p.path, o2);
      if (res.ok) return { ...res, c: li.rows.length - 1 };
      if (first === null) first = res.reason;
    }
    return { ok: false, reason: first === null ? 'nothing to try' : first };
  }
  const canAddCell = (screen, k, kind) => tryCells(screen, k, kind, (p, o) => probe([{ path: p, after: fmt(o) }])).ok;
  function addCell(screen, k, kind) {
    const r = tryCells(screen, k, kind, (p, o) => trialMulti([{ path: p, after: fmt(o) }], true));
    return r.ok ? { ok: true, reason: '', changed: true, c: r.c } : { ok: false, reason: r.reason, changed: false };
  }

  function beginDrag() { drag = { path: null, before: null, redo: redoStack.slice() }; }   // redo is kept if the drag is cancelled
  function endDrag() {
    const d = drag; drag = null;
    if (!d || !d.path) return;
    const after = bytesOf(d.path);
    if (!sameBytes(after, d.before)) record([{ path: d.path, before: d.before, after }]);
    else redoStack.splice(0, redoStack.length, ...d.redo);          // a net-zero drag is no edit: redo stays
  }
  function abortDrag() {
    const d = drag; drag = null;
    if (!d || !d.path) return;
    setBytes(d.path, d.before);
    reload(); tapCache.clear();
    redoStack.splice(0, redoStack.length, ...d.redo);
  }

  function undo() {
    const e = undoStack.pop();
    if (!e) return false;
    for (const c of [...e.changes].reverse()) setBytes(c.path, c.before);
    reload(); tapCache.clear(); redoStack.push(e);
    return true;
  }
  function redo() {
    const e = redoStack.pop();
    if (!e) return false;
    for (const c of e.changes) setBytes(c.path, c.after);
    reload(); tapCache.clear(); undoStack.push(e);
    return true;
  }

  return {
    get result() { return result; },
    get canUndo() { return undoStack.length > 0; },
    get canRedo() { return redoStack.length > 0; },
    files: () => files,
    blocks, screenEngine, setIds, setUsers, makeSet, includeSet, detach, probe, tapOptions, canAdd, addBlock, setRect, setKey, rowOf, wordsOf, setWordRect, setWordFont, setWordPlate, setKeys, setCellRect, setCellKey, moveCell, removeCell, duplicateCell, canAddCell, addCell, setFile, putFile, removeFile, addAsset, removeAsset, move, remove, duplicate, isPlain, addScreen, duplicateScreen, renameScreen, deleteScreen, setStart, setMenu, setScreenBg, beginDrag, endDrag, abortDrag, undo, redo,
    toZip: () => makeZip([...files].map(([path, e]) => ({ path, data: e.bytes }))),
  };
}
