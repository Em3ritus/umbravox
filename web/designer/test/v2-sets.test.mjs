// Designer 2.0 stage (c2), task 3: sets in the editor. A block copied from a set is edited in the set file; the loader
// judges every edit against every screen that includes the set; one undo step restores every file an edit touched.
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
const snap = (ed) => new Map([...ed.files()].map(([p, e]) => [p, [...e.bytes].join(',')]));
const same = (a, b) => assert.deepEqual([...a], [...b]);
const idx = (ed, id) => ed.result.screens.findIndex((s) => s.id === id);
const mk = () => createEditor(entries(BLANK), v2);
const back = (ed, screen) => ed.blocks(screen).findIndex((b) => b.set === 'bar' && b.setAt && b.setAt.item === 1);
const OTHERS = ['domain', 'codex', 'menu', 'mesh', 'omens', 'echoes', 'attune', 'aspect', 'detail', 'files'];

test('set copies are editable and edit the set file', () => {
  const ed = mk(), codex = idx(ed, 'codex'), domain = idx(ed, 'domain');
  const k = back(ed, codex), b = ed.blocks(codex)[k];
  assert.equal(b.set, 'bar');
  assert.equal(b.locked, false);
  assert.deepEqual(b.setAt, { item: 1, child: -1 });
  const screenBefore = text(ed, 'screens/codex.json'), setBefore = text(ed, 'sets/bar.json');
  const r = ed.setRect(codex, k, [b.x - 4, b.y, b.w, b.h]);
  assert.equal(r.ok, true, r.reason);
  assert.notEqual(text(ed, 'sets/bar.json'), setBefore);
  assert.equal(text(ed, 'screens/codex.json'), screenBefore);
  assert.equal(ed.blocks(domain)[back(ed, domain)].x, b.x - 4);
  assert.equal(ed.undo(), true);
  assert.equal(text(ed, 'sets/bar.json'), setBefore);
});

test('setUsers lists the screens that include the set, in manifest order', () => {
  const ed = mk();
  assert.deepEqual(ed.setUsers('bar'), OTHERS);
  assert.deepEqual(ed.setIds(), ['bar']);
});

test('a set edit that breaks another screen is refused', () => {
  const ed = mk(), codex = idx(ed, 'codex'), domain = idx(ed, 'domain');
  const list = ed.blocks(domain).find((b) => b.set === null && /list/.test(b.label));
  assert.ok(list, ed.blocks(domain).map((b) => b.label).join('|'));
  const k = back(ed, codex), b = ed.blocks(codex)[k], before = snap(ed);
  const r = ed.setRect(codex, k, [list.x, list.y, b.w, b.h]);
  assert.equal(r.ok, false);
  assert.match(r.reason, /screens\/[a-z0-9_]+\.json/);
  assert.deepEqual([...snap(ed)], [...before]);
  assert.equal(ed.canUndo, false);
});

test('a partly loaded set stays locked', () => {
  const e = entries(BLANK), s = JSON.parse(dec.decode(e.get('sets/bar.json').bytes));
  s.blocks.push({ type: 'text', rect: [0, 100, 40, 20], text: 'X', ink: 'nonsense-ink' });
  const bytes = new TextEncoder().encode(JSON.stringify(s));
  e.set('sets/bar.json', { bytes, size: bytes.length });
  const ed = createEditor(e, v2), codex = idx(ed, 'codex');   // draft mode loads the set without the bad block
  const rows = ed.blocks(codex).filter((b) => b.set === 'bar');
  assert.ok(rows.length > 0);
  for (const b of rows) { assert.equal(b.locked, true); assert.equal(b.lockReason, 'the set bar has problems: fix it in the JSON view'); }
  const k = ed.blocks(codex).findIndex((b) => b.set === 'bar'), before = snap(ed);
  const er = ed.setRect(codex, k, [0, 4, 480, 44]);
  assert.equal(er.ok, false);
  assert.equal(er.reason, 'the set bar has problems: fix it in the JSON view');
  assert.deepEqual([...snap(ed)], [...before]);
});

test('an unreadable set file locks its copies', () => {
  const e = entries(BLANK);
  e.set('sets/bar.json', { bytes: new TextEncoder().encode('{nope'), size: 5 });
  const ed = createEditor(e, v2);
  const rows = ed.blocks(idx(ed, 'codex')).filter((b) => b.set === 'bar');
  assert.ok(rows.every((b) => b.locked && /the set bar has problems/.test(b.lockReason)));
});

function scanWithTitleBetween(ed) {
  const scan = idx(ed, 'scan'), rows = ed.blocks(scan);
  const box = rows.findIndex((b) => b.item === 0), menu = rows.findIndex((b) => b.item === 2);
  return { scan, box, menu };
}

test('makeSet takes two blocks into a new set; one undo restores all three files', () => {
  const ed = mk(), { scan, box, menu } = scanWithTitleBetween(ed);
  const before = snap(ed);
  const r = ed.makeSet(scan, [menu, box], 'top');
  assert.equal(r.ok, true, r.reason);
  const set = JSON.parse(text(ed, 'sets/top.json'));
  assert.deepEqual(set.blocks.map((b) => b.type), ['group', 'button']);
  const sc = JSON.parse(text(ed, 'screens/scan.json'));
  assert.deepEqual(sc.blocks.map((b) => b.include || b.type), ['top', 'text']);
  assert.deepEqual(JSON.parse(text(ed, 'theme.json')).sets, ['bar', 'top']);
  assert.deepEqual(ed.setUsers('top'), ['scan']);
  const rows = ed.blocks(scan).filter((b) => b.set === 'top');
  assert.equal(rows.length, 2);
  assert.ok(rows.every((b) => !b.locked));
  assert.equal(ed.undo(), true);
  assert.deepEqual([...snap(ed)], [...before]);          // sets/top.json is gone again
  assert.equal(ed.files().has('sets/top.json'), false);
  assert.equal(ed.canUndo, false);
  assert.equal(ed.redo(), true);
  assert.ok(ed.files().has('sets/top.json'));
});

test('makeSet refusals leave every file alone', () => {
  const ed = mk(), codex = idx(ed, 'codex'), scan = idx(ed, 'scan');
  const before = snap(ed);
  const scanRows = ed.blocks(scan), codexRows = ed.blocks(codex);
  assert.equal(ed.makeSet(codex, [codexRows.findIndex((b) => b.set === 'bar')], 'mine').ok, false);   // an include copy
  assert.match(ed.makeSet(codex, [codexRows.findIndex((b) => b.set === 'bar')], 'mine').reason, /pick whole blocks/);
  const withGroup = ed.addBlock(scan, 'text');                                                         // something to refuse by id instead
  assert.equal(withGroup.ok, true);
  const before2 = snap(ed);
  assert.match(ed.makeSet(scan, [0], 'bar').reason, /there is already a set "bar"/);
  assert.equal(ed.makeSet(scan, [0], 'Top').ok, false);
  assert.equal(ed.makeSet(scan, [], 'x1').ok, false);
  assert.equal(ed.makeSet(scan, [999], 'x1').ok, false);
  assert.deepEqual([...snap(ed)], [...before2]);
  void before; void scanRows;
});

test('makeSet refuses a group child', () => {
  const ed = mk(), scan = idx(ed, 'scan');
  const s = JSON.parse(text(ed, 'screens/scan.json'));
  s.blocks[0].blocks = [{ type: 'text', rect: [0, 0, 40, 20], text: 'IN' }];
  assert.equal(ed.setFile('screens/scan.json', JSON.stringify(s)).ok, true);
  const kid = ed.blocks(scan).findIndex((b) => b.child >= 0);
  assert.ok(kid >= 0);
  const before = snap(ed);
  const r = ed.makeSet(scan, [kid], 'kid');
  assert.equal(r.ok, false);
  assert.equal(r.reason, 'pick whole blocks on this screen');
  assert.deepEqual([...snap(ed)], [...before]);
});

test('the fifth set is refused by the loader', () => {
  const ed = mk();
  let last = null;
  for (let i = 0; i < 6; i++) {
    const screen = idx(ed, ['scan', 'domain', 'codex', 'menu', 'mesh', 'omens'][i]);
    const rows = ed.blocks(screen), k = rows.findIndex((b) => b.set === null && b.child < 0 && b.item >= 0 && !b.locked);
    assert.ok(k >= 0);
    const before = snap(ed);
    last = ed.makeSet(screen, [k], `s${i}`);
    if (!last.ok) { assert.deepEqual([...snap(ed)], [...before]); break; }
  }
  assert.equal(last.ok, false);
  assert.match(last.reason, /set/i);
  assert.equal(ed.setIds().length, 4);
});

test('includeSet then detach leaves the blocks in the screen and the set alone', () => {
  const ed = mk();
  assert.equal(ed.addScreen('fresh').ok, true);
  const fresh = idx(ed, 'fresh');
  const setBefore = text(ed, 'sets/bar.json');
  assert.equal(ed.includeSet(fresh, 'nope').ok, false);
  let n = ed.blocks(fresh).filter((b) => b.set === 'bar').length;
  assert.equal(n, 2);                                    // addScreen already includes the bar; a second include is a second copy
  assert.equal(ed.includeSet(fresh, 'bar').ok, true);
  assert.equal(ed.blocks(fresh).filter((b) => b.set === 'bar').length, 4);
  const k = ed.blocks(fresh).findIndex((b) => b.set === 'bar');
  const d = ed.detach(fresh, k);
  assert.equal(d.ok, true, d.reason);
  const f = JSON.parse(text(ed, 'screens/fresh.json'));
  assert.equal(f.blocks.filter((b) => b.include).length, 1);
  assert.equal(f.blocks[0].type, 'group');
  assert.equal(f.blocks[1].type, 'button');
  assert.equal(text(ed, 'sets/bar.json'), setBefore);
  assert.deepEqual(ed.setIds(), ['bar']);
  assert.equal(ed.detach(fresh, ed.blocks(fresh).findIndex((b) => b.set === null)).ok, false);
});

test('a set with a group maps its children in the loader order', () => {
  const ed = mk(), scan = idx(ed, 'scan');
  const s = JSON.parse(text(ed, 'screens/scan.json'));
  s.blocks[0].blocks = [{ type: 'text', rect: [4, 4, 40, 20], text: 'IN' }];
  assert.equal(ed.setFile('screens/scan.json', JSON.stringify(s)).ok, true);
  assert.equal(ed.makeSet(scan, [ed.blocks(scan).findIndex((b) => b.item === 0 && b.child < 0), ed.blocks(scan).findIndex((b) => b.item === 2)], 'grp').ok, true);
  const rows = ed.blocks(scan).filter((b) => b.set === 'grp');
  assert.deepEqual(rows.map((b) => b.setAt), [{ item: 0, child: -1 }, { item: 0, child: 0 }, { item: 1, child: -1 }]);
  const kid = ed.blocks(scan).findIndex((b) => b.set === 'grp' && b.setAt.child === 0), kb = ed.blocks(scan)[kid];
  assert.equal(ed.setRect(scan, kid, [kb.x + 4, kb.y, kb.w, kb.h]).ok, true);
  assert.deepEqual(JSON.parse(text(ed, 'sets/grp.json')).blocks[0].blocks[0].rect, [8, 4, 40, 20]);   // relative to its group
});

// ---- fix wave M7: the gaps the final review named ----
test('the same set included twice on one screen: each copy maps to its own place in the set', () => {
  const ed = mk();
  assert.equal(ed.addScreen('twice').ok, true);
  const s = idx(ed, 'twice');
  assert.equal(ed.includeSet(s, 'bar').ok, true);
  const rows = ed.blocks(s).filter((b) => b.set === 'bar');
  assert.deepEqual(rows.map((b) => b.setAt), [{ item: 0, child: -1 }, { item: 1, child: -1 }, { item: 0, child: -1 }, { item: 1, child: -1 }]);
  assert.equal(new Set(rows.map((b) => b.item)).size, 2);
  const k = ed.blocks(s).findIndex((b, i, all) => b.set === 'bar' && b.setAt.item === 1 && all.slice(0, i).filter((c) => c.set === 'bar').length === 3);   // the second copy's BACK
  const b = ed.blocks(s)[k];
  const before = JSON.parse(text(ed, 'sets/bar.json'));
  assert.equal(ed.setRect(s, k, [b.x - 8, b.y, b.w, b.h]).ok, true);
  const after = JSON.parse(text(ed, 'sets/bar.json'));
  assert.deepEqual(after.blocks[0], before.blocks[0]);
  assert.equal(after.blocks[1].rect[0], before.blocks[1].rect[0] - 8);
  assert.equal(JSON.parse(text(ed, 'screens/twice.json')).blocks.filter((x) => x.include).length, 2);
});

test('redo of makeSet writes the same bytes as the first time', () => {
  const ed = mk(), { scan, box, menu } = scanWithTitleBetween(ed);
  assert.equal(ed.makeSet(scan, [menu, box], 'top').ok, true);
  const done = snap(ed);
  assert.equal(ed.undo(), true);
  assert.equal(ed.redo(), true);
  assert.deepEqual([...snap(ed)], [...done]);
});

test('undo of includeSet and of detach restores the screen byte for byte', () => {
  const ed = mk();
  assert.equal(ed.addScreen('fresh').ok, true);
  const fresh = idx(ed, 'fresh'), start = snap(ed);
  assert.equal(ed.includeSet(fresh, 'bar').ok, true);
  const included = snap(ed);
  assert.equal(ed.undo(), true);
  assert.deepEqual([...snap(ed)], [...start]);
  assert.equal(ed.redo(), true);
  assert.deepEqual([...snap(ed)], [...included]);
  assert.equal(ed.detach(fresh, ed.blocks(fresh).findIndex((b) => b.set === 'bar')).ok, true);
  assert.notDeepEqual([...snap(ed)], [...included]);
  assert.equal(ed.undo(), true);
  assert.deepEqual([...snap(ed)], [...included]);
});

test('a cell edit on a list inside a set goes to the set file', () => {
  const ed = mk(), codex = idx(ed, 'codex');
  const k = ed.blocks(codex).findIndex((b) => b.h >= 200 && b.set === null);
  assert.ok(k >= 0);
  const made = ed.makeSet(codex, [k], 'lst');
  assert.equal(made.ok, true, made.reason);
  const kk = ed.blocks(codex).findIndex((b) => b.set === 'lst');
  assert.ok(kk >= 0);
  const screenBefore = text(ed, 'screens/codex.json'), setBefore = text(ed, 'sets/lst.json');
  const row = ed.rowOf(codex, kk);
  assert.equal(row.err, undefined);
  const r = ed.setCellRect(codex, kk, 0, [20, 4, 200, 30]);
  assert.equal(r.ok, true, r.reason);
  assert.equal(text(ed, 'screens/codex.json'), screenBefore);
  assert.notEqual(text(ed, 'sets/lst.json'), setBefore);
  assert.deepEqual(JSON.parse(text(ed, 'sets/lst.json')).blocks[0].rows[0].rect, [20, 4, 200, 30]);
  const s2 = ed.setCellKey(codex, kk, 0, 'skip_first', true);
  assert.equal(s2.ok, true, s2.reason);
  assert.equal(JSON.parse(text(ed, 'sets/lst.json')).blocks[0].rows[0].skip_first, true);
  assert.equal(ed.undo(), true);
  assert.equal(JSON.parse(text(ed, 'sets/lst.json')).blocks[0].rows[0].skip_first, undefined);
});

// ---- final review Minor 1: includeSet puts the include before the alert block, as addBlock does ----
for (const [name, rel] of [['built-in', 'ui/v2/builtin'], ['blocks-demo', 'docs/v2/examples/blocks-demo']]) {
  test(`${name} Scan (alert block present): includeSet goes before the alert and is accepted`, () => {
    const ed = createEditor(entries(path.join(ROOT, rel)), v2), scan = idx(ed, 'scan');
    if (name === 'built-in') {   // its bars set holds the screen's one on_hold, so a second copy is refused for that: a hold-free set
      const th = idx(ed, 'themes'), k = ed.blocks(th).findIndex((b) => b.item === 0 && b.child < 0);
      const m = ed.makeSet(th, [k], 'tiny');
      assert.equal(m.ok, true, m.reason);
    }
    const ids = name === 'built-in' ? ['tiny'] : ed.setIds();
    assert.ok(ids.length > 0, 'the theme has a set');
    const holdsAlert = (b) => b && (b.type === 'alert' || (b.type === 'group' && (b.blocks || []).some((c) => c && c.type === 'alert')));
    const items = () => JSON.parse(text(ed, 'screens/scan.json')).blocks;
    assert.ok(items().findIndex(holdsAlert) >= 0, 'its Scan holds an alert block');
    const before = snap(ed), n = items().length;
    const r = ed.includeSet(scan, ids[0]);
    assert.equal(r.ok, true, r.reason);
    const after = items();
    assert.equal(after.length, n + 1);
    const inc = after.map((b, i) => (b.include === ids[0] ? i : -1)).filter((i) => i >= 0);
    assert.ok(inc.at(-1) < after.findIndex(holdsAlert), `the new include (item ${inc.at(-1)}) is before the first item that holds an alert (${after.findIndex(holdsAlert)})`);
    assert.equal(ed.undo(), true);
    assert.deepEqual([...snap(ed)], [...before]);
  });
}
