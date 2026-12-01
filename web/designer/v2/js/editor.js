// Designer 2.0 stage (b2a): the editing model. The theme is its own JSON files; an edit changes one value or one array
// position in one screen file, reloads through the wasm bridge, and is undone when the device loader finds the theme worse
// than before. No DOM here, and no rule of the format: the page proposes a rect, the loader decides.
import { problemLine } from './bridge.js';
import { makeZip } from '../../js/zip.js';
import { CAP } from './files.js';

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
  else if (typeof it.source === 'string' && it.source) parts.push(clip(it.source, 24));
  if (it.type === 'group' && Array.isArray(it.blocks)) parts.push(`(${it.blocks.length} inside)`);
  return clip(parts.join(' '), 60);
}

export function createEditor(entries, v2) {
  const files = new Map(entries);                    // path -> {bytes, size}; replaced entry by entry, never mutated
  let result = v2.load(files);
  const undoStack = [], redoStack = [];              // {changes: [{path, before, after}]}: the files' bytes before and after one edit (null = absent)
  let drag = null;                                   // {path, before} while a drag is open

  const textOf = (p) => dec.decode(files.get(p).bytes);
  const bytesOf = (p) => (files.has(p) ? files.get(p).bytes : null);
  // Store bytes (or remove the file for null). Like a loaded file, bytes past CAP are not kept; size is the real length.
  const setBytes = (p, b) => { if (b === null) files.delete(p); else files.set(p, { bytes: b.length > CAP ? b.subarray(0, CAP) : b, size: b.length }); };
  const sameBytes = (a, b) => a === b || (!!a && !!b && a.length === b.length && a.every((v, i) => v === b[i]));
  const record = (changes) => { undoStack.push({ changes }); if (undoStack.length > UNDO_DEPTH) undoStack.shift(); };
  const reload = () => { result = v2.load(files); };
  const screenPath = (screen) => (result.screens[screen] ? `screens/${result.screens[screen].id}.json` : null);

  function blocks(screen) {
    const p = screenPath(screen);
    if (!p || !result.drawable) return [];
    let file = null;
    try { file = JSON.parse(textOf(p)); } catch { /* an unreadable file: its blocks are all locked below */ }
    const copies = new Map();                        // include item -> how many of its copies came so far
    return v2.blocks(screen).map((b) => {
      const top = file && b.item >= 0 && Array.isArray(file.blocks) ? file.blocks[b.item] : null;
      const it = top && b.child >= 0 && Array.isArray(top.blocks) ? top.blocks[b.child] : top;
      const n = top && top.include !== undefined ? (copies.set(b.item, (copies.get(b.item) || 0) + 1), copies.get(b.item)) : 0;
      return { ...b, path: p, locked: !top || top.include !== undefined, label: labelOf(it, n) };
    });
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
  function trialMulti(list, rec) {
    const befores = list.map((c) => bytesOf(c.path));
    const prev = result, prevLines = new Set(prev.problems.map(problemLine));
    list.forEach((c) => setBytes(c.path, c.after));
    reload();
    // Worse = the loader now lists a problem it did not list before (a swap of one problem for another counts), or the
    // theme is no longer drawable or accepted. When the list is capped (more) an added problem past the cap is not visible.
    const fresh = result.problems.find((p) => !prevLines.has(problemLine(p)));
    const worse = !result.drawable || (prev.ok && !result.ok) || (!prev.ok && (!!fresh || (result.more && !prev.more)));
    if (worse) {
      const reason = fresh ? problemLine(fresh) : result.why;
      list.forEach((c, i) => setBytes(c.path, befores[i]));
      reload();
      return { ok: false, reason, changed: false };
    }
    if (rec && !drag) record(list.map((c, i) => ({ path: c.path, before: befores[i], after: bytesOf(c.path) })));
    else if (drag && !drag.path) drag.path = list[0].path, drag.before = befores[0];
    redoStack.length = 0;
    return { ok: true, reason: '', changed: true };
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
    if (b.locked) return { err: { ok: false, reason: 'this block comes from a set: edit it in the set' } };
    return { b, path: b.path };
  }

  function setRect(screen, k, rect) {
    if (!Array.isArray(rect) || rect.length !== 4 || !rect.every(Number.isInteger)) return { ok: false, reason: 'a rect is four whole numbers' };
    const p = pick(screen, k);
    if (p.err) return p.err;
    const g = p.b.group >= 0 ? blocks(screen)[p.b.group] : null;
    const rel = g ? [rect[0] - g.x, rect[1] - g.y, rect[2], rect[3]] : rect;
    return apply(p.path, (o) => { const t = locate(o, p.b); t.arr[t.idx].rect = rel; });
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

  function setKey(screen, k, key, value) {
    if (key === 'type' || key === 'rect') return { ok: false, reason: key === 'rect' ? 'the rect is set by moving or resizing' : 'a block\'s type cannot change' };
    const p = pick(screen, k);
    if (p.err) return p.err;
    return apply(p.path, (o) => { const it = locate(o, p.b); if (value === undefined) delete it.arr[it.idx][key]; else it.arr[it.idx][key] = value; });
  }

  // Raw text of an existing theme .json file, stored as typed.
  function setFile(path, str) {
    if (!/^(theme\.json|(screens|sets)\/[^/]+\.json)$/.test(path) || !files.has(path)) return { ok: false, reason: `${path} is not a theme file`, changed: false };
    try { JSON.parse(str); } catch (e) { return { ok: false, reason: e.message, changed: false }; }
    if (str === textOf(path)) return { ok: true, reason: '', changed: false };
    return trial(path, enc.encode(str), true);
  }

  // The device's file-name rule for pictures and fonts (docs/v2/format.md).
  const assetName = (p) => /^art\/[a-z0-9_-]{1,19}\.art$/.test(p) || /^fonts\/[a-z0-9_-]{1,19}\.fnt$/.test(p);
  function putGate(path, bytes) {
    if (!assetName(path)) return { ok: false, reason: `${path}: pictures are art/<a-z0-9_->.art, fonts fonts/<a-z0-9_->.fnt (1-19 characters)`, changed: false };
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
    if (!assetName(path)) return { ok: false, reason: `${path} is not a picture or font`, changed: false };
    if (!files.has(path)) return { ok: false, reason: `${path} is not in the theme`, changed: false };
    return trial(path, null, true);
  }

  // A picture or font and its name in theme.json's `art` / `fonts` list, changed together (the loader refuses a listed file
  // that is absent and a block naming an unlisted one). A used picture cannot be removed: the loader refuses, all reverts.
  function assetChange(path, bytes, adding) {
    const kind = path.startsWith('art/') ? 'art' : 'fonts', name = path.slice(kind.length + 1);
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
    if (!assetName(path)) return { ok: false, reason: `${path} is not a picture or font`, changed: false };
    if (!files.has(path)) return { ok: false, reason: `${path} is not in the theme`, changed: false };
    return assetChange(path, null, false);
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
    reload();
    redoStack.splice(0, redoStack.length, ...d.redo);
  }

  function undo() {
    const e = undoStack.pop();
    if (!e) return false;
    for (const c of [...e.changes].reverse()) setBytes(c.path, c.before);
    reload(); redoStack.push(e);
    return true;
  }
  function redo() {
    const e = redoStack.pop();
    if (!e) return false;
    for (const c of e.changes) setBytes(c.path, c.after);
    reload(); undoStack.push(e);
    return true;
  }

  return {
    get result() { return result; },
    get canUndo() { return undoStack.length > 0; },
    get canRedo() { return redoStack.length > 0; },
    files: () => files,
    blocks, setRect, setKey, setFile, putFile, removeFile, addAsset, removeAsset, move, remove, duplicate, beginDrag, endDrag, abortDrag, undo, redo,
    toZip: () => makeZip([...files].map(([path, e]) => ({ path, data: e.bytes }))),
  };
}
