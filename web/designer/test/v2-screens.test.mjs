// Designer 2.0 stage (c1), task 2: add, duplicate, rename, delete screens; start, menu, background. The device loader judges each.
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
const fresh = () => createEditor(entries(BLANK), v2);
const text = (ed, p) => dec.decode(ed.files().get(p).bytes);
const jsonOf = (e, p) => JSON.parse(dec.decode(e.get(p).bytes));
const snap = (ed) => new Map([...ed.files()].map(([p, e]) => [p, dec.decode(e.bytes)]));
const idx = (ed, id) => ed.result.screens.findIndex((s) => s.id === id);
const unreachable = (ed, id) => ed.result.problems.some((p) => p.file === `screens/${id}.json` && /cannot be reached/.test(p.reason));
// Give a screen a plain button to go:menu (so it can be the start screen and still reach the rest).
function hub(ed, id) {
  const o = jsonOf(ed.files(), `screens/${id}.json`);
  o.blocks.push({ type: 'button', rect: [8, 60, 108, 92], label: 'MENU', on_tap: 'go:menu' }, { type: 'button', rect: [130, 60, 108, 92], label: 'SCAN', on_tap: 'go:scan' });
  const r = ed.setFile(`screens/${id}.json`, JSON.stringify(o)); assert.equal(r.ok, true, r.reason);
}
// Add a button to a screen (in its file) that goes to `to`; returns its top-level index.
function tap(ed, id, to) {
  const o = jsonOf(ed.files(), `screens/${id}.json`);
  o.blocks.push({ type: 'button', rect: [8, 260, 108, 44], label: 'X', on_tap: to });
  const r = ed.setFile(`screens/${id}.json`, JSON.stringify(o)); assert.equal(r.ok, true, r.reason);
  return o.blocks.length - 1;
}

test('addScreen: a new plain screen, unreachable but kept', () => {
  const ed = fresh();
  const r = ed.addScreen('about');
  assert.equal(r.ok, true, r.reason); assert.equal(ed.result.screens[r.screen].id, 'about');
  assert.ok(unreachable(ed, 'about'), JSON.stringify(ed.result.problems));
  const o = JSON.parse(text(ed, 'screens/about.json'));
  assert.deepEqual(o.blocks[0], { include: 'bar' });
  assert.equal(o.blocks[1].text, 'ABOUT');
  assert.ok(text(ed, 'screens/about.json').endsWith('}\n'));
  assert.equal(ed.isPlain(r.screen), true);
  assert.equal(ed.isPlain(idx(ed, 'scan')), false);
  ed.undo(); assert.ok(!ed.files().has('screens/about.json')); assert.ok(!jsonOf(ed.files(), 'theme.json').screens.includes('about'));
});
test('addScreen: bad or taken ids are refused, nothing written', () => {
  const ed = fresh();
  for (const id of ['Codex', 'a-b', 'x'.repeat(16), '', 'menu', '../x']) { const r = ed.addScreen(id); assert.equal(r.ok, false, id); assert.ok(r.reason); }
  assert.equal(ed.canUndo, false);
});
test('addScreen on a theme that already has problems: added, old problems stay', () => {
  const ed = fresh();
  assert.equal(ed.addScreen('a').ok, true);
  const r = ed.addScreen('b'); assert.equal(r.ok, true, r.reason);
  assert.ok(unreachable(ed, 'a') && unreachable(ed, 'b'));
});
test('addScreen stops at 21 screens of your own', () => {
  const ed = fresh();
  for (let i = 0; i < 21; i++) assert.equal(ed.addScreen('s' + i).ok, true, 's' + i);
  const r = ed.addScreen('one_more'); assert.equal(r.ok, false); assert.match(r.reason, /21/);
  assert.equal(ed.duplicateScreen(idx(ed, 's0'), 'dup').ok, false);
});
test('engine screens cannot be duplicated, renamed or deleted', () => {
  const ed = fresh(), s = idx(ed, 'codex'), before = snap(ed);
  for (const r of [ed.duplicateScreen(s, 'cx'), ed.renameScreen(s, 'cx'), ed.deleteScreen(s)]) { assert.equal(r.ok, false); assert.match(r.reason, /codex/); assert.match(r.reason, /device screen/); }
  assert.deepEqual(snap(ed), before); assert.equal(ed.canUndo, false);
});
test('renameScreen rewrites go: taps, start, menu; one undo puts all back', () => {
  const ed = fresh();
  const a = ed.addScreen('about').screen;
  hub(ed, 'about');
  tap(ed, 'menu', 'go:about');
  assert.equal(ed.setStart(a).ok, true); assert.equal(ed.setMenu(a).ok, true);
  const before = snap(ed);
  const r = ed.renameScreen(a, 'info'); assert.equal(r.ok, true, r.reason);
  const f = ed.files();
  assert.ok(f.has('screens/info.json') && !f.has('screens/about.json'));
  const m = jsonOf(f, 'theme.json');
  assert.equal(m.screens[a], 'info'); assert.equal(m.start, 'info'); assert.equal(m.menu, 'info');
  assert.ok(text(ed, 'screens/menu.json').includes('"go:info"') && !text(ed, 'screens/menu.json').includes('go:about'));
  assert.equal(ed.result.screens[a].id, 'info');
  ed.undo(); assert.deepEqual(snap(ed), before);
});
test('renameScreen: refuses a bad or taken id', () => {
  const ed = fresh(), a = ed.addScreen('about').screen;
  assert.equal(ed.renameScreen(a, 'scan').ok, false); assert.equal(ed.renameScreen(a, 'Bad!').ok, false);
});
test('deleteScreen: refuses start and menu; retargets go: taps to back', () => {
  const ed = fresh(), a = ed.addScreen('about').screen;
  hub(ed, 'about'); const k = tap(ed, 'menu', 'go:about');
  assert.equal(ed.setStart(a).ok, true);
  assert.match(ed.deleteScreen(a).reason, /start/);
  assert.equal(ed.setStart(idx(ed, 'scan')).ok, true);
  assert.equal(ed.setMenu(a).ok, true);
  assert.match(ed.deleteScreen(a).reason, /menu/);
  assert.equal(ed.setMenu(idx(ed, 'menu')).ok, true);
  const before = snap(ed);
  const r = ed.deleteScreen(a); assert.equal(r.ok, true, r.reason);
  assert.deepEqual(r.retargeted, [{ path: 'screens/menu.json', item: k }]);
  assert.equal(jsonOf(ed.files(), 'screens/menu.json').blocks[k].on_tap, 'back');
  assert.ok(!ed.files().has('screens/about.json')); assert.ok(!jsonOf(ed.files(), 'theme.json').screens.includes('about'));
  ed.undo(); assert.deepEqual(snap(ed), before);
});
test('setStart, setMenu, setScreenBg change theme.json / the screen file', () => {
  const ed = fresh(), a = ed.addScreen('about').screen;
  hub(ed, 'about'); tap(ed, 'menu', 'go:about');
  assert.equal(ed.setStart(a).ok, true); assert.equal(jsonOf(ed.files(), 'theme.json').start, 'about');
  assert.equal(ed.setMenu(a).ok, true); assert.equal(jsonOf(ed.files(), 'theme.json').menu, 'about');
  assert.equal(ed.setScreenBg(a, 'panel').ok, true); assert.equal(jsonOf(ed.files(), 'screens/about.json').bg, 'panel');
  assert.equal(ed.setScreenBg(a, undefined).ok, true); assert.ok(!('bg' in jsonOf(ed.files(), 'screens/about.json')));
  ed.undo(); assert.equal(jsonOf(ed.files(), 'screens/about.json').bg, 'panel');
  ed.undo(); ed.undo(); assert.equal(jsonOf(ed.files(), 'theme.json').menu, 'menu');
  assert.equal(ed.setStart(99).ok, false);
});
test('duplicateScreen copies blocks under the new id', () => {
  const ed = fresh(), a = ed.addScreen('a').screen;
  const r = ed.duplicateScreen(a, 'b'); assert.equal(r.ok, true, r.reason);
  assert.equal(ed.result.screens[r.screen].id, 'b');
  assert.deepEqual(jsonOf(ed.files(), 'screens/b.json'), jsonOf(ed.files(), 'screens/a.json'));
  assert.ok(unreachable(ed, 'b'));
  ed.undo(); assert.ok(!ed.files().has('screens/b.json'));
});
test('renameScreen: a still-unreachable screen can be renamed (stays flagged)', () => {
  const ed = fresh(), a = ed.addScreen('screen1').screen, before = snap(ed);
  const r = ed.renameScreen(a, 'about'); assert.equal(r.ok, true, r.reason);
  assert.ok(ed.files().has('screens/about.json') && !ed.files().has('screens/screen1.json'));
  assert.ok(unreachable(ed, 'about'));
  ed.undo(); assert.deepEqual(snap(ed), before);
});
