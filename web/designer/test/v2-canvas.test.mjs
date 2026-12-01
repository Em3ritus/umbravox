// Designer 2.0 stage (b2a), task 4: the parts of the canvas overlay that need no DOM.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { overlayModel, downloadGate, nextSelection } from '../v2/js/canvas.js';

const B = (x, locked = false) => ({ type: 1, x, y: 10, w: 20, h: 8, group: -1, item: 0, child: -1, locked });

test('one box per block in block (z) order; handles only on the selected unlocked box', () => {
  const m = overlayModel([B(0), B(30), B(60, true)], 1);
  assert.deepEqual(m.map((b) => b.i), [0, 1, 2]);
  assert.deepEqual(m.map((b) => b.selected), [false, true, false]);
  assert.deepEqual(m.map((b) => b.handles), [false, true, false]);
  assert.deepEqual(m[1].rect, [30, 10, 20, 8]);
});

test('a locked block is marked locked and never gets handles, even selected', () => {
  const m = overlayModel([B(0, true)], 0);
  assert.equal(m[0].locked, true);
  assert.equal(m[0].handles, false);
  assert.equal(m[0].selected, true);
});

test('nothing selected: no handles anywhere', () => {
  assert.ok(overlayModel([B(0), B(30)], null).every((b) => !b.handles && !b.selected));
});

test('download is offered only when the device would accept the theme and no screen is too slow', () => {
  assert.deepEqual(downloadGate({ ok: true }, ['green', 'amber']), { ok: true, why: '' });
  assert.equal(downloadGate({ ok: false, why: 'x' }, ['green']).ok, false);
  const slow = downloadGate({ ok: true }, ['green', 'red']);
  assert.equal(slow.ok, false);
  assert.match(slow.why, /too slow/);
});

test('after forward, back or duplicate the selection follows the block; with no such block it stays put', () => {
  const bl = [{ item: 0, child: -1, group: -1 }, { item: 1, child: -1, group: -1 }, { item: 2, child: -1, group: -1 }];
  assert.equal(nextSelection(bl, bl[0], 1, 0), 1);
  assert.equal(nextSelection(bl, bl[2], 1, 2), 2, 'past the end: stay');
  assert.equal(nextSelection(bl, bl[0], -1, 0), 0, 'before the start: stay');
  const kids = [{ item: 0, child: -1, group: -1 }, { item: 0, child: 0, group: 0 }, { item: 0, child: 1, group: 0 }];
  assert.equal(nextSelection(kids, kids[1], 1, 1), 2);
  assert.equal(nextSelection(kids, kids[2], 1, 2), 2);
});

test('the overlay carries each block\'s label, falling back to its number', () => {
  const m = overlayModel([{ ...B(0), label: 'count wifi.count' }, B(30)], null);
  assert.equal(m[0].label, 'count wifi.count');
  assert.equal(m[1].label, 'block 2');
});

test('a set copy carries its set id, is dashed (fromset) and is locked only when the editor says so', () => {
  const m = overlayModel([{ ...B(0), set: 'bar' }, { ...B(30, true), set: 'bar' }, B(60)], 0);
  assert.deepEqual(m.map((b) => b.set), ['bar', 'bar', null]);
  assert.deepEqual(m.map((b) => b.locked), [false, true, false]);
  assert.equal(m[0].handles, true);
});

// ---- task 6: the row template adapter ----
import path from 'node:path';
import { before } from 'node:test';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { loadModule, walk } from './_v2wasm.mjs';
import { rowAdapter } from '../v2/js/canvas.js';
import { cellFields } from '../v2/js/panel.js';
import { suggestions } from '../v2/js/props.js';

let v2;
before(async () => { v2 = createV2(await loadModule()); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const mkEd = () => createEditor(entries(path.join(ROOT, 'docs/v2/examples/blank')), v2);
const codexList = (ed) => { const s = ed.result.screens.findIndex((x) => x.id === 'codex'); return [s, ed.blocks(s).findIndex((b) => b.h >= 200)]; };

test('rowAdapter: one block for the codex text cell, shaped like a canvas block', () => {
  const ed = mkEd(), [s, k] = codexList(ed), a = rowAdapter(ed, s, k);
  assert.deepEqual(a.blocks(s), [{ x: 10, y: 6, w: 300, h: 30, label: 'text name', group: -1, locked: false, item: 0, child: -1 }]);
});

test('rowAdapter: setRect moves the cell through the editor; one drag is one undo step', () => {
  const ed = mkEd(), [s, k] = codexList(ed), a = rowAdapter(ed, s, k);
  a.beginDrag();
  const r = a.setRect(s, 0, [20, 4, 200, 30]);
  a.endDrag();
  assert.equal(r.ok, true, r.reason);
  assert.deepEqual(ed.rowOf(s, k).cells[0].rect, [20, 4, 200, 30]);
  assert.equal(ed.undo(), true);
  assert.deepEqual(ed.rowOf(s, k).cells[0].rect, [10, 6, 300, 30]);
});

test('rowAdapter: duplicate and remove go to the cell calls; an err row has no blocks', () => {
  const ed = mkEd(), [s, k] = codexList(ed), a = rowAdapter(ed, s, k);
  assert.equal(a.duplicate(s, 0).ok, true);
  assert.equal(a.blocks(s).length, 2);
  assert.equal(a.remove(s, 1).ok, true);
  assert.equal(a.blocks(s).length, 1);
  const t = ed.blocks(s).findIndex((b) => b.h < 200);
  assert.deepEqual(rowAdapter(ed, s, t).blocks(s), []);
});

test('cell panel: fields from CELL_PROPS; field, when and before suggest the list fields (when also !forms)', () => {
  const f = cellFields({ kind: 'text', rect: [0, 0, 1, 1], field: 'name' });
  assert.equal(f.find((x) => x.key === 'field').value, 'name');
  const ctx = { rowFields: ['name', 'hidden'] };
  const sug = (key) => suggestions('cell', f.find((x) => x.key === key).entry, ctx);
  assert.deepEqual(sug('field'), ['name', 'hidden']);
  assert.deepEqual(sug('before'), ['name', 'hidden']);
  assert.deepEqual(sug('when'), ['name', '!name', 'hidden', '!hidden']);
  assert.deepEqual(sug('ink'), []);
});

test('task 7: shown[i] === false marks a row hidden; selectable still', () => {
  const m = overlayModel([B(0), B(30)], 1, [true, false]);
  assert.deepEqual(m.map((b) => b.hidden), [false, true]);
  assert.equal(m[1].handles, true);
  assert.ok(overlayModel([B(0)], null).every((b) => b.hidden === false));
});
