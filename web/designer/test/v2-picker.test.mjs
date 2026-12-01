// Designer 2.0 stage (c1), task 5: the tap picker. tapOptions offers only what the loader takes (probe), and changes nothing.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const blank = () => createEditor(entries(path.join(ROOT, 'docs/v2/examples/blank')), v2);
const at = (ed, id) => ed.result.screens.findIndex((s) => s.id === id);
const snap = (ed) => JSON.stringify([...ed.files()].map(([p, e]) => [p, Array.from(e.bytes)]));
const find = (ed, screen, type) => ed.blocks(at(ed, screen)).findIndex((b) => b.label.startsWith(type));
const acts = (o) => o.map((x) => x.action);
// A fresh button (on_tap "back") on a screen: it is no screen's only link, so it can be re-pointed anywhere.
const freshButton = (ed, screen) => { const s = at(ed, screen); assert.ok(ed.addBlock(s, 'button').ok); return [s, ed.blocks(s).length - 1]; };

test('tapOptions on a fresh button offers go:<every screen but detail>, back, menu; not go:detail', () => {
  const ed = blank(), [s, k] = freshButton(ed, 'scan');
  const o = ed.tapOptions(s, k, 'on_tap');
  for (const sc of ed.result.screens) if (sc.id !== 'detail') assert.ok(acts(o).includes(`go:${sc.id}`), sc.id);
  assert.ok(!acts(o).includes('go:detail'));
  assert.ok(acts(o).includes('back') && acts(o).includes('menu'));
  const grp = (a) => o.find((x) => x.action === a).group;
  assert.equal(grp('go:menu'), 'go'); assert.equal(grp('back'), 'move'); assert.equal(grp('menu'), 'move'); assert.equal(grp('mark_poi'), 'screen');
  const order = o.map((x) => ['go', 'move', 'screen'].indexOf(x.group));
  assert.deepEqual(order, [...order].sort());
});

test('tapOptions on a menu button does not offer a re-point that orphans its screen', () => {
  const ed = blank(), m = at(ed, 'menu'), k = ed.blocks(m).findIndex((b) => b.set === null && b.label.startsWith('button'));
  const cur = JSON.parse(new TextDecoder().decode(ed.files().get('screens/menu.json').bytes)).blocks[ed.blocks(m)[k].item].on_tap;
  const o = acts(ed.tapOptions(m, k, 'on_tap'));
  assert.ok(o.includes(cur), 'the current value stays offered');
  assert.ok(!o.some((a) => a.startsWith('go:') && a !== cur));
});

test('tapOptions offers a screen added a moment ago', () => {
  const ed = blank(); assert.ok(ed.addScreen('about').ok);
  const [s, k] = freshButton(ed, 'scan');
  assert.ok(acts(ed.tapOptions(s, k, 'on_tap')).includes('go:about'));
});

test('tapOptions on a scan button does not offer files.yes (a Files action)', () => {
  const ed = blank(), [s, k] = freshButton(ed, 'scan');
  const o = acts(ed.tapOptions(s, k, 'on_tap'));
  assert.ok(!o.includes('files.yes'));
  assert.ok(o.includes('mark_poi'));
});

test('tapOptions on a list offers open', () => {
  const ed = blank(), c = at(ed, 'codex'), k = find(ed, 'codex', 'list');
  assert.ok(k >= 0);
  assert.ok(acts(ed.tapOptions(c, k, 'on_tap')).includes('open'));
});

test('tapOptions on a locked block or a missing block is empty', () => {
  const ed = blank();
  assert.deepEqual(ed.tapOptions(at(ed, 'scan'), 9999, 'on_tap'), []);
});

test('tapOptions leaves files, undo and redo unchanged', () => {
  const ed = blank(), [s, k] = freshButton(ed, 'scan');
  const before = snap(ed), cu = ed.canUndo, cr = ed.canRedo, res = ed.result;
  ed.tapOptions(s, k, 'on_tap'); ed.tapOptions(s, k, 'on_hold');
  assert.equal(snap(ed), before); assert.equal(ed.canUndo, cu); assert.equal(ed.canRedo, cr);
  assert.equal(ed.result.ok, res.ok);
  ed.undo(); assert.ok(ed.canRedo); ed.tapOptions(s, k, 'on_tap'); assert.ok(ed.canRedo);
});

test('tapOptions on a theme that already has a problem still offers back', () => {
  const ed = blank(); assert.ok(ed.addScreen('about').ok);   // an unlinked screen: the theme has a problem now
  assert.equal(ed.result.ok, false);
  const [s, k] = freshButton(ed, 'scan');
  assert.ok(acts(ed.tapOptions(s, k, 'on_tap')).includes('back'));
});

test('tapOptions on_hold, and what it offers the loader really takes through setKey', () => {
  const ed = blank(), [s, k] = freshButton(ed, 'scan');
  const o = ed.tapOptions(s, k, 'on_hold');
  assert.ok(o.length > 0);
  for (const x of [o[0], o[o.length - 1]]) { const r = ed.setKey(s, k, 'on_hold', x.action); assert.equal(r.ok, true, `${x.action}: ${r.reason}`); ed.undo(); }
});

import { tapGroups } from '../v2/js/panel.js';
test('tapGroups: Go to, Move, This screen in order; a hand-written current value comes first', () => {
  const o = [{ action: 'go:menu', group: 'go' }, { action: 'back', group: 'move' }, { action: 'mark_poi', group: 'screen' }];
  assert.deepEqual(tapGroups(o, 'back'), [{ label: 'Go to', items: ['go:menu'] }, { label: 'Move', items: ['back'] }, { label: 'This screen', items: ['mark_poi'] }]);
  assert.deepEqual(tapGroups(o, 'weird')[0], { label: null, items: ['weird'] });
  assert.deepEqual(tapGroups([{ action: 'back', group: 'move' }], '').map((g) => g.label), ['Move']);
});
