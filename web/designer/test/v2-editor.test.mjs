// Designer 2.0 stage (b2a), task 2: the editing model. Edits change the theme's own JSON, the device loader judges them
// (through the wasm bridge), and an edit that makes the theme worse is undone with the loader's reason.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { readZip } from '../v2/js/files.js';
import { loadModule, walk } from './_v2wasm.mjs';
import { imageToArt, artToBin } from '../js/artfmt.js';
import { encodeFont, parseBdf } from '../js/fontfmt.js';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

const BUILTIN = path.join(ROOT, 'ui/v2/builtin');
const DEMO = path.join(ROOT, 'docs/v2/examples/blocks-demo');
const dec = new TextDecoder(), enc = new TextEncoder();
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const text = (ed, p) => dec.decode(ed.files().get(p).bytes);
const put = (e, p, o) => { const b = enc.encode(typeof o === 'string' ? o : JSON.stringify(o)); e.set(p, { bytes: b, size: b.length }); };
const jsonOf = (e, p) => JSON.parse(dec.decode(e.get(p).bytes));
const screenIndex = (ed, id) => ed.result.screens.findIndex((s) => s.id === id);
const find = (ed, screen, pred) => ed.blocks(screen).findIndex(pred);

// The first plain (not included, not group) block of type `type` in any screen: {screen, k, file, b}.
function plain(ed, type) {
  const e = ed.files();
  for (let s = 0; s < ed.result.screens.length; s++) {
    const f = jsonOf(e, `screens/${ed.result.screens[s].id}.json`);
    const k = find(ed, s, (b) => b.group < 0 && b.child < 0 && f.blocks[b.item] && !f.blocks[b.item].include && f.blocks[b.item].type === type);
    if (k >= 0) return { screen: s, k, file: f, b: ed.blocks(s)[k] };
  }
  throw new Error('no plain ' + type);
}
// The first group with children (not from an include).
function group(ed) {
  const e = ed.files();
  for (let s = 0; s < ed.result.screens.length; s++) {
    const f = jsonOf(e, `screens/${ed.result.screens[s].id}.json`);
    const bl = ed.blocks(s);
    const g = bl.findIndex((b) => b.child < 0 && b.group < 0 && f.blocks[b.item] && f.blocks[b.item].type === 'group' && !f.blocks[b.item].include && f.blocks[b.item].blocks && f.blocks[b.item].blocks.length && ['text', 'value', 'button'].includes(f.blocks[b.item].blocks[0].type));   // a first child that takes `scale`
    if (g >= 0) {
      const c = bl.findIndex((b) => b.group === g && b.child === 0);
      return { screen: s, g, c, file: f };
    }
  }
  throw new Error('no group with children');
}

test('setRect changes only that block\'s rect; undo restores byte-equal text; redo reapplies', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  const p = `screens/${ed.result.screens[screen].id}.json`;
  const before = text(ed, p);
  assert.equal(ed.setRect(screen, k, [b.x, b.y, b.w, b.h]).ok, true);       // the same rect: nothing changes, no undo step
  assert.equal(ed.canUndo, false);
  const moved = ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]);
  assert.equal(moved.ok, true, moved.reason);
  const after = jsonOf(ed.files(), p), was = JSON.parse(before);
  const item = ed.blocks(screen)[k].item;
  assert.deepEqual(after.blocks[item].rect, [b.x + 4, b.y, b.w, b.h]);
  for (const key of Object.keys(was.blocks[item])) if (key !== 'rect') assert.deepEqual(after.blocks[item][key], was.blocks[item][key], key);
  assert.equal(ed.blocks(screen)[k].x, b.x + 4);
  assert.equal(ed.canUndo, true);
  assert.equal(ed.undo(), true);
  assert.equal(text(ed, p), before);
  assert.equal(ed.blocks(screen)[k].x, b.x);
  assert.equal(ed.redo(), true);
  assert.equal(ed.blocks(screen)[k].x, b.x + 4);
});

test('moving a group moves its children (their JSON stays relative); a child dragged out of its group is refused', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, g, c } = group(ed);
  const gb = ed.blocks(screen)[g], cb = ed.blocks(screen)[c];
  const p = `screens/${ed.result.screens[screen].id}.json`;
  const childJson = JSON.stringify(jsonOf(ed.files(), p).blocks[gb.item].blocks[0]);
  const r = ed.setRect(screen, g, [gb.x - 4, gb.y, gb.w, gb.h]);
  assert.equal(r.ok, true, r.reason);
  assert.equal(ed.blocks(screen)[c].x, cb.x - 4);
  assert.equal(JSON.stringify(jsonOf(ed.files(), p).blocks[gb.item].blocks[0]), childJson);
  const kept = text(ed, p);
  const bad = ed.setRect(screen, c, [gb.x - 40, cb.y, cb.w, cb.h]);       // left of the group
  assert.equal(bad.ok, false);
  assert.ok(bad.reason.length > 0);
  assert.equal(text(ed, p), kept);
});

test('a rect off the screen is refused with the loader\'s reason and leaves no undo step', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  const p = `screens/${ed.result.screens[screen].id}.json`, before = text(ed, p);
  const r = ed.setRect(screen, k, [-10, b.y, b.w, b.h]);
  assert.equal(r.ok, false);
  assert.ok(r.reason.length > 0);
  assert.equal(text(ed, p), before);
  assert.equal(ed.result.ok, true);
  assert.equal(ed.canUndo, false);
});

test('move: the first block back is a no-op; forward swaps with the next and undo restores', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const screen = screenIndex(ed, 'scan');
  const p = 'screens/scan.json', before = text(ed, p);
  const k0 = find(ed, screen, (b) => b.item === 0);
  const r = ed.move(screen, k0, -1);
  assert.equal(r.ok, true);
  assert.equal(ed.canUndo, false);
  const r2 = ed.move(screen, k0, 1);
  assert.equal(r2.ok, true, r2.reason);
  const f = jsonOf(ed.files(), p), was = JSON.parse(before);
  assert.deepEqual(f.blocks[1], was.blocks[0]);
  assert.deepEqual(f.blocks[0], was.blocks[1]);
  ed.undo();
  assert.equal(text(ed, p), before);
});

test('remove and duplicate edit the array; undo restores', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, file, b } = plain(ed, 'text');
  const p = `screens/${ed.result.screens[screen].id}.json`, before = text(ed, p);
  const n = file.blocks.length, item = b.item;
  const d = ed.duplicate(screen, k);
  assert.equal(d.ok, true, d.reason);
  let f = jsonOf(ed.files(), p);
  assert.equal(f.blocks.length, n + 1);
  const snap = (v) => Math.round((v + 8) / 4) * 4;
  assert.deepEqual(f.blocks[item + 1].rect, [snap(file.blocks[item].rect[0]), snap(file.blocks[item].rect[1]), file.blocks[item].rect[2], file.blocks[item].rect[3]]);
  ed.undo();
  assert.equal(text(ed, p), before);
  const r = ed.remove(screen, k);
  if (r.ok) { f = jsonOf(ed.files(), p); assert.equal(f.blocks.length, n - 1); ed.undo(); assert.equal(text(ed, p), before); }
  else assert.ok(r.reason.length > 0, 'a refused delete says why');
});

test('a theme that is already refused can still be edited, unless the edit adds problems', () => {
  const e = entries(BUILTIN);
  const scan = jsonOf(e, 'screens/scan.json');
  scan.blocks.unshift({ type: 'text', rect: [0, 0, 10, 10], colour: 'ice' });     // one problem: this item is dropped
  put(e, 'screens/scan.json', scan);
  const ed = createEditor(e, v2);
  assert.equal(ed.result.ok, false);
  assert.equal(ed.result.problems.length, 1);
  const screen = screenIndex(ed, 'scan');
  // the dropped item leaves a gap: the first kept block is file item 1, and an edit lands on that item
  const k = find(ed, screen, (b) => b.item === 1 && b.child < 0 && b.group < 0);
  assert.ok(k >= 0);
  const b = ed.blocks(screen)[k];
  const ok = ed.setRect(screen, k, [b.x, b.y + 4, b.w, b.h]);
  assert.equal(ok.ok, true, ok.reason);
  assert.deepEqual(jsonOf(ed.files(), 'screens/scan.json').blocks[1].rect, [b.x, b.y + 4, b.w, b.h]);
  assert.equal(ed.result.problems.length, 1);
  const worse = ed.setRect(screen, k, [-10, b.y, b.w, b.h]);                      // a second problem
  assert.equal(worse.ok, false);
  assert.equal(ed.result.problems.length, 1);
});

test('a screen file that is not valid JSON is refused without throwing', () => {
  const e = entries(BUILTIN);
  const good = dec.decode(e.get('screens/scan.json').bytes);
  const cut = good.slice(0, good.indexOf('{"type": "group", "rect": [124') + 16);   // cut inside the second item (the first, a group, is whole)
  put(e, 'screens/scan.json', cut);
  const ed = createEditor(e, v2);
  assert.equal(ed.result.ok, false);
  const screen = screenIndex(ed, 'scan');
  const k = ed.blocks(screen).findIndex((b) => b.item === 0);
  assert.ok(k >= 0, 'the first item was read before the cut');
  const b = ed.blocks(screen)[k];
  const r = ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]);
  assert.equal(r.ok, false);
  assert.match(r.reason, /valid JSON/);
  assert.equal(dec.decode(ed.files().get('screens/scan.json').bytes), cut);
  assert.equal(ed.canUndo, false);
});

test('a drag is one undo step; abortDrag restores the start and adds none', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  const p = `screens/${ed.result.screens[screen].id}.json`, before = text(ed, p);
  ed.beginDrag();
  for (let i = 1; i <= 5; i++) assert.equal(ed.setRect(screen, k, [b.x + i, b.y, b.w, b.h]).ok, true);
  ed.endDrag();
  assert.equal(ed.blocks(screen)[k].x, b.x + 5);
  assert.equal(ed.undo(), true);
  assert.equal(text(ed, p), before);
  assert.equal(ed.canUndo, false);
  ed.beginDrag();
  ed.setRect(screen, k, [b.x + 3, b.y, b.w, b.h]);
  ed.abortDrag();
  assert.equal(text(ed, p), before);
  assert.equal(ed.blocks(screen)[k].x, b.x);
  assert.equal(ed.canUndo, false);
});

test('blocks from an include edit the set; they are locked only when the set file is unreadable', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const screen = screenIndex(ed, 'scan');
  const f = jsonOf(ed.files(), 'screens/scan.json');
  const k = find(ed, screen, (b) => f.blocks[b.item] && f.blocks[b.item].include);
  assert.ok(k >= 0);
  const b = ed.blocks(screen)[k];
  assert.equal(b.locked, false);
  assert.ok(b.set);
  const p = `sets/${b.set}.json`, setBefore = text(ed, p), scanBefore = text(ed, 'screens/scan.json');
  const r = ed.setRect(screen, k, [b.x, b.y + 4, b.w, b.h]);
  assert.equal(r.ok, true, r.reason);
  assert.notEqual(text(ed, p), setBefore);
  assert.equal(text(ed, 'screens/scan.json'), scanBefore);
  const e = entries(BUILTIN);
  put(e, p, '{not json');
  const bad = createEditor(e, v2);                 // an unreadable set: no copy is drawn, and none is ever editable
  assert.ok(bad.blocks(screen).every((x) => x.set === null || x.locked));
});

for (const [name, dir] of [['built-in', BUILTIN], ['blocks-demo', DEMO]]) {
  test(`${name}: an unedited editor's zip keeps every file (JSON by value, the rest byte for byte)`, async () => {
    const src = entries(dir), ed = createEditor(new Map(src), v2);
    const zip = ed.toZip();
    const { entries: back } = await readZip(zip);
    assert.deepEqual([...back.keys()].sort(), [...src.keys()].sort());
    for (const [p, e] of src) {
      if (p.endsWith('.json')) assert.deepEqual(JSON.parse(dec.decode(back.get(p).bytes)), JSON.parse(dec.decode(e.bytes)), p);
      else assert.deepEqual([...back.get(p).bytes], [...e.bytes], p);
    }
  });
}

// The zip, unpacked into a folder named `name`, run through tools/sdput.py's own checks (its `transcript` command builds
// every upload step and refuses a name the device would not accept). Returns {status, out}.
async function sdput(zip, name, extra = {}) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'uv2-zip-'));
  try {
    const dir = path.join(tmp, name);
    const { entries: back } = await readZip(zip);
    for (const [p, e] of [...back, ...Object.entries(extra)]) {
      const f = path.join(dir, p);
      fs.mkdirSync(path.dirname(f), { recursive: true });
      fs.writeFileSync(f, e.bytes || e);
    }
    const r = spawnSync('python3', ['-I', path.join(ROOT, 'tools/sdput.py'), 'transcript', dir], { encoding: 'utf8' });
    return { status: r.status, out: r.stdout + r.stderr };
  } finally { fs.rmSync(tmp, { recursive: true, force: true }); }
}

test('an edited theme\'s zip passes tools/sdput.py and loads to the same pictures as the page showed', async () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  assert.equal(ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]).ok, true);
  const zip = ed.toZip();
  const r = await sdput(zip, 'edited');
  assert.equal(r.status, 0, r.out);
  assert.match(r.out, /\/themes\/edited\/theme\.json/);
  const hash = (img) => { let h = 2166136261; for (const v of img.data) h = Math.imul(h ^ v, 16777619) >>> 0; return h; };
  const shown = ed.result.screens.map((_, i) => hash(v2.render(i, 0)));
  const { entries: back } = await readZip(zip);
  const again = v2.load(back);
  assert.equal(again.ok, true, again.why);
  assert.deepEqual(again.screens.map((_, i) => hash(v2.render(i, 0))), shown);
});

test('the sdput check can fail: a picture name the device refuses is caught', async () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const r = await sdput(ed.toZip(), 'control', { 'art/Bad Name.art': new Uint8Array([1, 2, 3]) });
  assert.notEqual(r.status, 0);
  assert.match(r.out, /not a name the device accepts/);
});

test('an edit reports whether it changed anything (a move past either end changes nothing)', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const screen = screenIndex(ed, 'scan');
  const k0 = find(ed, screen, (b) => b.item === 0);
  assert.equal(ed.move(screen, k0, -1).changed, false);
  assert.equal(ed.move(screen, k0, 1).changed, true);
  const b = ed.blocks(screen).find((x) => x.item === 1);
  const k = ed.blocks(screen).findIndex((x) => x.item === 1);
  assert.equal(ed.setRect(screen, k, [b.x, b.y, b.w, b.h]).changed, false);
});

test('an edit that swaps one problem for another is undone (a count is not the rule)', () => {
  // A scripted loader: block 0's x decides the problems (0: P1, 5: P2, 10: none), so only the revert rule is under test.
  const P = (reason) => ({ file: 'screens/a.json', screen: 0, item: 0, child: -1, key: '', reason });
  const stub = {
    load(files) {
      const x = JSON.parse(dec.decode(files.get('screens/a.json').bytes)).blocks[0].rect[0];
      const problems = x === 0 ? [P('first')] : x === 5 ? [P('second')] : [];
      return { ok: problems.length === 0, why: problems.length ? problems[0].reason : '', drawable: true, problems, more: false,
        name: 'n', author: 'a', screens: [{ id: 'a', engine: -1 }], start: 0 };
    },
    blocks: () => [{ type: 0, x: 0, y: 0, w: 10, h: 10, group: -1, item: 0, child: -1 }],
  };
  const e = new Map();
  put(e, 'screens/a.json', { blocks: [{ type: 'text', rect: [0, 0, 10, 10] }] });
  const ed = createEditor(e, stub);
  assert.equal(ed.result.problems[0].reason, 'first');
  const before = text(ed, 'screens/a.json');
  const swap = ed.setRect(0, 0, [5, 0, 10, 10]);                 // P1 gone, P2 new: the count is still 1
  assert.equal(swap.ok, false);
  assert.equal(swap.reason, 'screens/a.json \u00b7 item 0: second');
  assert.equal(text(ed, 'screens/a.json'), before);
  assert.equal(ed.result.problems[0].reason, 'first');
  const fix = ed.setRect(0, 0, [10, 0, 10, 10]);                 // no problems at all
  assert.equal(fix.ok, true, fix.reason);
  assert.equal(ed.result.ok, true);
});

test('every block has a readable label from its own JSON: type, then its words or source', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const scan = screenIndex(ed, 'scan');
  const f = jsonOf(ed.files(), 'screens/scan.json');
  const bl = ed.blocks(scan);
  const first = bl.find((b) => b.item === 0 && b.child === 0);   // the first count, inside the first group
  assert.match(first.label, /^count/);
  assert.match(first.label, /wifi\.count/);
  assert.match(bl.find((b) => f.blocks[b.item].type === 'group' && b.group < 0).label, /^group/);
  const copies = bl.filter((b) => f.blocks[b.item].include).map((b) => b.label);
  assert.ok(copies.length > 1);
  assert.ok(copies.every((l) => /\(set bars\)$/.test(l) && !l.includes('#')), copies.join(' | '));   // the set block's own label, then the set
  const setFile = jsonOf(ed.files(), 'sets/bars.json');
  assert.match(copies[0], new RegExp(`^${setFile.blocks[0].type} `));
  for (const b of bl) { assert.equal(typeof b.label, 'string'); assert.ok(b.label.length > 0 && b.label.length <= 60, b.label); }
});

test('a label from hostile theme text is one short plain line', () => {
  const e = entries(BUILTIN);
  const f = jsonOf(e, 'screens/scan.json');
  f.blocks.push({ type: 'text', rect: [0, 0, 40, 12], text: 'A\nB<img src=x onerror=1>' + 'z'.repeat(200) });
  put(e, 'screens/scan.json', f);
  const ed = createEditor(e, v2);
  const scan = screenIndex(ed, 'scan');
  const b = ed.blocks(scan).find((x) => x.item === f.blocks.length - 1);
  if (b) { assert.ok(!/[\u0000-\u001f]/.test(b.label), 'no control characters'); assert.ok(b.label.length <= 60); assert.match(b.label, /^text/); }
});

test('a duplicate of an off-grid block lands on the 4 px grid', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  const p = `screens/${ed.result.screens[screen].id}.json`;
  assert.equal(ed.setRect(screen, k, [b.x + 1, b.y + 3, b.w, b.h]).ok, true);
  const item = ed.blocks(screen)[k].item;
  assert.equal(ed.duplicate(screen, k).ok, true);
  const r = jsonOf(ed.files(), p).blocks[item + 1].rect;
  assert.equal(r[0] % 4, 0, `x ${r[0]} is on the grid`);
  assert.equal(r[1] % 4, 0, `y ${r[1]} is on the grid`);
  assert.ok(r[0] > b.x + 1 && r[1] > b.y + 3, 'the copy is still offset down and right');
});

test('an aborted drag keeps the redo stack', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  assert.equal(ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]).ok, true);
  ed.undo();
  assert.equal(ed.canRedo, true);
  ed.beginDrag();
  assert.equal(ed.setRect(screen, k, [b.x + 2, b.y, b.w, b.h]).ok, true);
  ed.abortDrag();
  assert.equal(ed.canRedo, true, 'redo survives a cancelled drag');
  assert.equal(ed.redo(), true);
  assert.equal(ed.blocks(screen)[k].x, b.x + 4);
});

// ---- (b2b) task 1: keys, raw files, art and fonts, bytes-based undo ----
const pathOf = (ed, screen) => `screens/${ed.result.screens[screen].id}.json`;

test('setKey sets, changes and deletes one key; undo/redo are byte-equal; a no-op leaves no undo step', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  const p = pathOf(ed, screen), before = text(ed, p), al = () => jsonOf(ed.files(), p).blocks[b.item].align;
  const r = ed.setKey(screen, k, 'align', 'right');
  assert.equal(r.ok, true, r.reason);
  assert.equal(al(), 'right');
  assert.equal(ed.setKey(screen, k, 'align', 'right').changed, false);       // same value: nothing
  assert.equal(ed.setKey(screen, k, 'align', 'center').changed, true);
  assert.equal(ed.setKey(screen, k, 'align', undefined).changed, true);
  assert.equal('align' in jsonOf(ed.files(), p).blocks[b.item], false);
  assert.equal(ed.setKey(screen, k, 'align', undefined).changed, false);     // already absent
  assert.equal(ed.undo(), true); assert.equal(al(), 'center');
  assert.equal(ed.redo(), true); assert.equal('align' in jsonOf(ed.files(), p).blocks[b.item], false);
  while (ed.undo());
  assert.equal(text(ed, p), before);                                          // byte-equal after all the way back
});

test('setKey refuses type and rect, locked and missing blocks, with nothing changed', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k } = plain(ed, 'text');
  const p = pathOf(ed, screen), before = text(ed, p);
  assert.equal(ed.setKey(screen, k, 'type', 'value').ok, false);
  assert.equal(ed.setKey(screen, k, 'rect', [0, 0, 4, 4]).ok, false);
  assert.equal(ed.setKey(screen, 9999, 'ink', 1).ok, false);
  let locked = null;
  for (let s = 0; s < ed.result.screens.length && !locked; s++) { const i = ed.blocks(s).findIndex((b) => b.locked); if (i >= 0) locked = [s, i]; }
  if (locked) assert.equal(ed.setKey(locked[0], locked[1], 'ink', 1).ok, false);
  assert.equal(text(ed, p), before);
  assert.equal(ed.canUndo, false);
});

test('setKey on a child block edits the child; a key the loader refuses reverts with the loader\'s reason', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, g, c } = group(ed);
  const p = pathOf(ed, screen), gi = ed.blocks(screen)[g].item;
  assert.equal(ed.setKey(screen, c, 'scale', 2).ok, true);
  assert.equal(jsonOf(ed.files(), p).blocks[gi].blocks[0].scale, 2);
  ed.undo();
  const t = plain(ed, 'text'), tp = pathOf(ed, t.screen), before = text(ed, tp);
  const bad = ed.setKey(t.screen, t.k, 'scale', 9);
  assert.equal(bad.ok, false);
  assert.match(bad.reason, /scale/);
  assert.equal(text(ed, tp), before);
  assert.equal(ed.canUndo, false);
});

test('setFile: parse failure, no-op, accepted as typed (formatting kept), refused by the loader, undo/redo', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const p = pathOf(ed, 0), before = text(ed, p);
  const bad = ed.setFile(p, '{ not json');
  assert.equal(bad.ok, false); assert.ok(bad.reason.length > 0);
  assert.equal(text(ed, p), before);
  assert.deepEqual({ ok: true, changed: false }, { ok: ed.setFile(p, before).ok, changed: ed.setFile(p, before).changed });
  assert.equal(ed.canUndo, false);
  const typed = JSON.stringify(JSON.parse(before));                          // compact: differs in bytes, same meaning
  const r = ed.setFile(p, typed);
  assert.equal(r.ok, true, r.reason); assert.equal(r.changed, true);
  assert.equal(text(ed, p), typed);
  const worse = JSON.parse(before); worse.blocks[0].scale = 9;
  const w = ed.setFile(p, JSON.stringify(worse));
  assert.equal(w.ok, false); assert.match(w.reason, /scale/);
  assert.equal(text(ed, p), typed);                                          // refused text reverted, last good kept
  assert.equal(ed.undo(), true); assert.equal(text(ed, p), before);
  assert.equal(ed.redo(), true); assert.equal(text(ed, p), typed);
});

test('setFile refuses a non-json or unknown path', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  assert.equal(ed.setFile('art/x.art', '{}').ok, false);
  assert.equal(ed.setFile('screens/nope.json', '{}').ok, false);
});

test('putFile / removeFile: name rules, add, replace, remove, undo to absent and back', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const bytes = new Uint8Array([1, 2, 3]);
  for (const bad of ['art/Bad.art', 'art/x.png', 'fonts/x.art', 'screens/x.art', 'art/a/b.art', 'art/.art', `art/${'a'.repeat(20)}.art`, 'theme.json'])
    assert.equal(ed.putFile(bad, bytes).ok, false, bad);
  assert.equal(ed.removeFile('art/none.art').ok, false);
  assert.equal(ed.removeFile('theme.json').ok, false);
  assert.equal(ed.canUndo, false);
  // A stub loader so only the file handling is under test (the real art parser would judge the bytes).
  const stub = { load: (f) => ({ ok: true, why: '', drawable: true, problems: [], more: false, name: 'n', author: 'a', screens: [{ id: 'a', engine: -1 }], start: 0 }), blocks: () => [] };
  const e = new Map(); put(e, 'screens/a.json', { blocks: [] });
  const s = createEditor(e, stub);
  assert.equal(s.putFile('art/x.art', bytes).changed, true);
  assert.deepEqual([...s.files().get('art/x.art').bytes], [1, 2, 3]);
  assert.equal(s.files().get('art/x.art').size, 3);
  assert.equal(s.putFile('art/x.art', new Uint8Array([1, 2, 3])).changed, false);
  assert.equal(s.putFile('art/x.art', new Uint8Array([9])).changed, true);
  assert.equal(s.removeFile('art/x.art').ok, true);
  assert.equal(s.files().has('art/x.art'), false);
  s.undo(); assert.deepEqual([...s.files().get('art/x.art').bytes], [9]);
  s.undo(); assert.deepEqual([...s.files().get('art/x.art').bytes], [1, 2, 3]);
  s.undo(); assert.equal(s.files().has('art/x.art'), false);
  assert.equal(s.canUndo, false);
  s.redo(); assert.equal(s.files().has('art/x.art'), true);
});

test('putFile: a valid listed picture loads; one over the cap is reverted with the loader\'s reason; undo restores it', () => {
  const ed = createEditor(entries(DEMO), v2);
  const art = (w, h) => { const d = [0x55, 0x56, 0x41, 0x52, 1, 0, w, 0, h, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0xFF, 0xFF, 100, 0]; for (let i = 0; i < Math.ceil(w * h / 2); i++) d.push(0x11); return new Uint8Array(d); };
  const good = art(4, 4), th = jsonOf(ed.files(), 'theme.json');
  th.art = ['big.art'];
  assert.equal(ed.putFile('art/big.art', good).ok, true);                     // unlisted: the loader does not read it yet
  const lt = ed.setFile('theme.json', JSON.stringify(th)); assert.equal(lt.ok, true, lt.reason);
  const r = ed.putFile('art/big.art', new Uint8Array(300000));               // over the 196608 cap
  assert.equal(r.ok, false); assert.match(r.reason, /big\.art/);
  assert.deepEqual([...ed.files().get('art/big.art').bytes], [...good]);       // the old picture is back
  assert.equal(ed.result.ok, true);
  assert.equal(ed.removeFile('art/big.art').ok, false);                       // listed by theme.json: the loader wants it
  assert.equal(ed.files().has('art/big.art'), true);
  ed.undo(); ed.undo();
  assert.equal(ed.files().has('art/big.art'), false);
});

test('undo depth is 100; a new edit clears redo; undo after a refused edit still works', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k } = plain(ed, 'text');
  for (let i = 1; i <= 105; i++) assert.equal(ed.setKey(screen, k, 'align', i % 2 ? 'right' : 'center').ok, true);
  let n = 0; while (ed.undo()) n++;
  assert.equal(n, 100);
  assert.equal(ed.canRedo, true);
  assert.equal(ed.setKey(screen, k, 'align', 'left').changed, true);
  assert.equal(ed.canRedo, false);
  const bad = ed.setKey(screen, k, 'scale', 9);
  assert.equal(bad.ok, false);
  assert.equal(ed.canUndo, true);
  assert.equal(ed.undo(), true);
});

// ---- b2b task 4: pictures and fonts as one-step changes (file + theme.json list) ----
const rgba = (w, h) => { const d = new Uint8ClampedArray(w * h * 4); for (let i = 0; i < w * h; i++) d.set([i * 7 & 255, i * 13 & 255, 200, 255], i * 4); return d; };
const v1Art = (w, h) => artToBin(imageToArt([rgba(w, h)], w, h, { w, h }));
const v1Font = () => encodeFont({ h: 8, ascent: 6, glyphs: Array.from({ length: 95 }, (_, i) => ({ code: 32 + i, adv: 5, w: 4, rows: [0, 6, 9, 9, 15, 9, 9, 0] })) });
const bdf = ['STARTFONT 2.1', 'FONTBOUNDINGBOX 5 8 0 -2', 'FONT_ASCENT 6', 'FONT_DESCENT 2', 'CHARS 1', 'STARTCHAR A', 'ENCODING 65', 'DWIDTH 5 0',
  'BBX 4 8 0 -2', 'BITMAP', '00', '60', '90', '90', 'F0', '90', '90', '00', 'ENDCHAR', 'ENDFONT'].join('\n');

test('addAsset: a v1 picture is listed and loaded in one step; a picture block can use it; undo removes both', () => {
  const ed = createEditor(entries(DEMO), v2);
  const th0 = text(ed, 'theme.json');
  const r = ed.addAsset('art/pic.art', v1Art(8, 6));
  assert.equal(r.ok, true, r.reason); assert.equal(r.changed, true);
  assert.deepEqual(jsonOf(ed.files(), 'theme.json').art, ['pic.art']);
  assert.equal(ed.result.ok, true);
  const sc = jsonOf(ed.files(), 'screens/about.json');
  sc.blocks.push({ type: 'picture', rect: [0, 0, 8, 6], art: 'pic.art' });
  assert.equal(ed.setFile('screens/about.json', JSON.stringify(sc)).ok, true);
  assert.equal(ed.removeAsset('art/pic.art').ok, false);                       // a block still names it
  assert.equal(ed.files().has('art/pic.art'), true);
  assert.equal(ed.undo(), true);                                              // the screen edit
  assert.equal(ed.undo(), true);                                              // the import: file and list together
  assert.equal(ed.files().has('art/pic.art'), false);
  assert.equal(text(ed, 'theme.json'), th0);
  assert.equal(ed.canUndo, false);
  assert.equal(ed.redo(), true);
  assert.equal(ed.files().has('art/pic.art'), true); assert.deepEqual(jsonOf(ed.files(), 'theme.json').art, ['pic.art']);
});

test('addAsset / removeAsset: fonts (encodeFont and parseBdf) are accepted and a text block can use one', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  for (const [name, bytes] of [['fonts/big.fnt', v1Font()], ['fonts/bdf.fnt', encodeFont(parseBdf(bdf))]]) {
    const r = ed.addAsset(name, bytes); assert.equal(r.ok, true, r.reason);
  }
  assert.deepEqual(jsonOf(ed.files(), 'theme.json').fonts, ['big.fnt', 'bdf.fnt']);
  const { screen, k } = plain(ed, 'text');
  const r = ed.setKey(screen, k, 'font', 'big.fnt'); assert.equal(r.ok, true, r.reason);
  assert.equal(ed.removeAsset('fonts/big.fnt').ok, false);
  assert.equal(ed.setKey(screen, k, 'font', undefined).ok, true);
  const rm = ed.removeAsset('fonts/big.fnt'); assert.equal(rm.ok, true, rm.reason);
  assert.deepEqual(jsonOf(ed.files(), 'theme.json').fonts, ['bdf.fnt']);
  assert.equal(ed.files().has('fonts/big.fnt'), false);
  ed.undo(); assert.equal(ed.files().has('fonts/big.fnt'), true); assert.deepEqual(jsonOf(ed.files(), 'theme.json').fonts, ['big.fnt', 'bdf.fnt']);
});

test('addAsset: over-cap art is refused with the loader\'s reason and nothing changes; bad names refused', () => {
  const ed = createEditor(entries(DEMO), v2);
  const th0 = text(ed, 'theme.json');
  const r = ed.addAsset('art/huge.art', new Uint8Array(300000));
  assert.equal(r.ok, false); assert.match(r.reason, /huge\.art/);
  assert.equal(ed.files().has('art/huge.art'), false);
  assert.equal(text(ed, 'theme.json'), th0);
  assert.equal(ed.canUndo, false);
  for (const bad of ['art/Bad.art', 'art/x.png', 'fonts/x.art', 'screens/a.json', 'theme.json', 'art/a/b.art'])
    assert.equal(ed.addAsset(bad, new Uint8Array([1])).ok, false, bad);
  assert.equal(ed.addAsset('art/x.art', 'no').ok, false);
  assert.equal(ed.removeAsset('art/none.art').ok, false);
  assert.equal(ed.removeAsset('theme.json').ok, false);
  assert.equal(text(ed, 'theme.json'), th0);
});

test('addAsset: replacing a listed file is a one-file step; an unparseable theme.json is refused', () => {
  const ed = createEditor(entries(DEMO), v2);
  assert.equal(ed.addAsset('art/p.art', v1Art(4, 4)).ok, true);
  const th = text(ed, 'theme.json');
  const r = ed.addAsset('art/p.art', v1Art(6, 4)); assert.equal(r.ok, true, r.reason);
  assert.equal(text(ed, 'theme.json'), th);
  assert.equal(ed.addAsset('art/p.art', v1Art(6, 4)).changed, false);
  ed.undo(); assert.equal(ed.files().get('art/p.art').bytes.length, v1Art(4, 4).length);
  const bad = entries(DEMO); put(bad, 'theme.json', '{nope');
  assert.equal(createEditor(bad, v2).addAsset('art/z.art', v1Art(4, 4)).ok, false);
});

test('a drag that ends where it began keeps the redo stack', () => {
  const ed = createEditor(entries(BUILTIN), v2);
  const { screen, k, b } = plain(ed, 'text');
  assert.equal(ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]).ok, true);   // the first edit of a file re-serialises it, so start from there
  assert.equal(ed.setRect(screen, k, [b.x + 8, b.y, b.w, b.h]).ok, true);
  ed.undo();
  assert.equal(ed.canRedo, true);
  ed.beginDrag();
  assert.equal(ed.setRect(screen, k, [b.x + 2, b.y, b.w, b.h]).ok, true);
  assert.equal(ed.setRect(screen, k, [b.x + 4, b.y, b.w, b.h]).ok, true);
  ed.endDrag();
  assert.equal(ed.canRedo, true, 'a net-zero drag is no edit');
  assert.equal(ed.redo(), true);
  assert.equal(ed.blocks(screen)[k].x, b.x + 8);
});
