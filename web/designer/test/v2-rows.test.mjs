// Designer 2.0 stage (c2), task 5: editing a list block's row template (its `rows` cells) through the editor. Every
// "allowed?" is the device loader's; the editor proposes and the loader judges.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

const BLANK = path.join(ROOT, 'docs/v2/examples/blank');
const dec = new TextDecoder();
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const text = (ed, p) => dec.decode(ed.files().get(p).bytes);
const mk = () => createEditor(entries(BLANK), v2);
const codex = (ed) => ed.result.screens.findIndex((s) => s.id === 'codex');
const listK = (ed, s) => ed.blocks(s).findIndex((b) => b.h >= 200);
const rows = (ed) => JSON.parse(text(ed, 'screens/codex.json')).blocks[2].rows;

test('rowOf: the codex list row', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s), r = ed.rowOf(s, k);
  assert.equal(r.err, undefined);
  assert.equal(r.w, ed.blocks(s)[k].w);
  assert.equal(r.h, 44);
  assert.deepEqual(r.cells, [{ c: 0, kind: 'text', rect: [10, 6, 300, 30], label: 'text name' }]);
  assert.deepEqual(r.fields, v2.listFields(s, k));
  assert.deepEqual(r.fields, ['name', 'hidden', 'chan', 'rssi', 'band', 'threat']);
});

test('rowOf: not a list, and a list with no row_h', () => {
  const ed = mk(), s = codex(ed);
  const t = ed.blocks(s).findIndex((b) => b.h < 200);
  assert.deepEqual(ed.rowOf(s, t), { err: 'not a list' });
  const k = listK(ed, s);
  let r = ed.setKey(s, k, 'row_h', undefined);
  if (!r.ok) {   // the loader needs row_h: build the case from the raw file
    const o = JSON.parse(text(ed, 'screens/codex.json'));
    delete o.blocks[2].row_h;
    r = ed.setFile('screens/codex.json', JSON.stringify(o));
  }
  if (r.ok) assert.deepEqual(ed.rowOf(s, k), { err: 'set row_h first' });
});

test('setCellRect moves the cell; one undo restores it', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s), before = text(ed, 'screens/codex.json');
  const r = ed.setCellRect(s, k, 0, [20, 4, 200, 30]);
  assert.equal(r.ok, true, r.reason);
  assert.notEqual(text(ed, 'screens/codex.json'), before);
  assert.deepEqual(ed.rowOf(s, k).cells[0].rect, [20, 4, 200, 30]);
  assert.equal(ed.undo(), true);
  assert.equal(text(ed, 'screens/codex.json'), before);
});

test('a cell outside the row is refused', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s), before = text(ed, 'screens/codex.json');
  const r = ed.setCellRect(s, k, 0, [10, 6, 600, 30]);
  assert.equal(r.ok, false);
  assert.match(r.reason, /cell 0 outside the row/);
  assert.equal(text(ed, 'screens/codex.json'), before);
});

test('addCell: a meter takes the first field the loader accepts; all four kinds can be added; 12 is the most', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s);
  for (const kind of ['text', 'box', 'frame', 'meter']) assert.equal(ed.canAddCell(s, k, kind), true, kind);
  const r = ed.addCell(s, k, 'meter');
  assert.equal(r.ok, true, r.reason);
  const c = rows(ed)[1];
  assert.equal(c.kind, 'meter');
  // The loader takes any field for a meter (it only reads it as a number), so the first candidate wins: the first field.
  assert.equal(c.field, ed.rowOf(s, k).fields[0]);
  assert.equal(r.c, 1);
  assert.ok(c.rect[2] <= 80 && c.rect[3] <= 16);
  while (rows(ed).length < 12) { const a = ed.addCell(s, k, 'box'); assert.equal(a.ok, true, a.reason); }
  assert.equal(ed.canAddCell(s, k, 'box'), false);
  assert.equal(ed.addCell(s, k, 'box').ok, false);
  assert.equal(rows(ed).length, 12);
});

test('setCellKey: when applies, a bad field is refused, kind and rect are not keys', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s);
  let r = ed.setCellKey(s, k, 0, 'when', '!hidden');
  assert.equal(r.ok, true, r.reason);
  assert.equal(rows(ed)[0].when, '!hidden');
  r = ed.setCellKey(s, k, 0, 'when', 'nosuch');
  assert.equal(r.ok, false);
  assert.ok(r.reason.length > 0);
  assert.equal(rows(ed)[0].when, '!hidden');
  assert.equal(ed.setCellKey(s, k, 0, 'kind', 'box').ok, false);
  assert.equal(ed.setCellKey(s, k, 0, 'rect', [0, 0, 1, 1]).ok, false);
  r = ed.setCellKey(s, k, 0, 'when', undefined);
  assert.equal(r.ok, true, r.reason);
  assert.equal('when' in rows(ed)[0], false);
});

test('moveCell, duplicateCell, removeCell', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s);
  assert.equal(ed.addCell(s, k, 'box').ok, true);
  assert.equal(ed.moveCell(s, k, 1, -1).ok, true);
  assert.equal(rows(ed)[0].kind, 'box');
  assert.equal(ed.duplicateCell(s, k, 0).ok, true);
  assert.equal(rows(ed).length, 3);
  assert.equal(ed.removeCell(s, k, 0).ok, true);
  assert.equal(rows(ed).length, 2);
  assert.equal(ed.removeCell(s, k, 9).ok, false);
});

test('a list inside a set is edited in the set file', () => {
  const ed = mk(), s = codex(ed), k = listK(ed, s);
  const r = ed.makeSet(s, [k], 'rowset');
  assert.equal(r.ok, true, r.reason);
  const k2 = ed.blocks(s).findIndex((b) => b.set === 'rowset');
  const e = ed.setCellRect(s, k2, 0, [12, 6, 200, 30]);
  assert.equal(e.ok, true, e.reason);
  assert.deepEqual(JSON.parse(text(ed, 'sets/rowset.json')).blocks[0].rows[0].rect, [12, 6, 200, 30]);
});
