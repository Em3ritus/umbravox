// Designer 2.0 (b2b+): the friendlier property panel. Labels and groups on every entry, suggestion lists the device
// loader accepts, the sub-form helpers, and the palette's role colours against ui/palette.cpp.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { insertIndex } from '../v2/js/newblock.js';
import { PROPS, SUGGEST, suggestions } from '../v2/js/props.js';
import { FORMS, formFor, formFits, formToTexts, formFromTexts, fieldsFor, splitGroups } from '../v2/js/panel.js';
import { ROLES } from '../js/palette.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

// ---- labels and groups ----
test('every entry has a plain label and a group; every type has an everyday set', () => {
  for (const [t, list] of Object.entries(PROPS)) {
    for (const p of list) {
      assert.ok(typeof p.label === 'string' && p.label.length >= 3 && p.label !== p.key, `${t}.${p.key}: label`);
      assert.ok(p.group === 'main' || p.group === 'more', `${t}.${p.key}: group`);
    }
    assert.ok(list.some((p) => p.group === 'main'), `${t}: has a main entry`);
  }
  const main = (t) => PROPS[t].filter((p) => p.group === 'main').map((p) => p.key);
  assert.deepEqual(main('text'), ['bg', 'on_tap', 'text', 'ink', 'scale', 'align']);
  for (const k of ['source', 'template', 'ink', 'scale']) assert.ok(main('value').includes(k), 'value ' + k);
  for (const k of ['label', 'on_tap', 'ink', 'bg', 'edge']) assert.ok(main('button').includes(k), 'button ' + k);
  assert.equal(PROPS.text.find((p) => p.key === 'ink').label, 'Text colour');
  assert.equal(PROPS.button.find((p) => p.key === 'on_tap').label, 'Tap action');
});

test('fieldsFor carries label, group, form and suggest; keys already set always show in main', () => {
  const f = fieldsFor('text', { type: 'text', text: 'HI', on_hold: 'mark_poi' });
  const by = Object.fromEntries(f.map((x) => [x.key, x]));
  assert.equal(by.ink.label, 'Text colour'); assert.equal(by.ink.group, 'main'); assert.equal(by.on_hold.group, 'more');
  assert.equal(by.underline.form, 'underline');
  const { main, more } = splitGroups(f);
  assert.ok(main.some((x) => x.key === 'on_hold'), 'a set key is shown in main');
  assert.ok(more.every((x) => !x.present), 'nothing set is hidden under More');
  assert.equal(main.length + more.length, f.length);
  assert.deepEqual(main.map((x) => x.key), f.filter((x) => main.includes(x)).map((x) => x.key));   // table order kept
});

// ---- suggestion lists are accepted by the loader ----
const dec = new TextDecoder(), enc = new TextEncoder();
const BASE = path.join(ROOT, 'docs/v2/examples/blocks-demo');
const SCREENS = ['scan', 'domain', 'codex', 'menu', 'mesh', 'omens', 'echoes', 'attune', 'aspect', 'detail', 'files', 'about', 'themes'];
const baseFiles = () => new Map(Object.entries(walk(BASE)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
// Put `block` (merged over `base`) on screen `sid` (a list replaces the screen's own); the problems that name it.
function onScreen(sid, block, base = {}) {
  const files = baseFiles(), p = `screens/${sid}.json`;
  const f = JSON.parse(dec.decode(files.get(p).bytes));
  if (block.type === 'list' || block.type === 'para') f.blocks = f.blocks.filter((b) => b.type !== block.type);
  const item = insertIndex(f.blocks, block.type);   // where the editor adds it: before the alert block (newblock.js insertIndex)
  f.blocks.splice(item, 0, { ...base, ...block });
  const b = enc.encode(JSON.stringify(f));
  files.set(p, { bytes: b, size: b.length });
  const r = v2.load(files);
  return r.problems.filter((q) => q.file === p && q.item === item && !/overlaps block \d+'s tap/.test(q.reason));
}
const okSomewhere = (make) => SCREENS.some((s) => onScreen(s, ...make(s)).length === 0);
const BTN = { type: 'button', rect: [4, 60, 100, 50] };

test('the baseline loads, so a problem below is the suggestion\'s', () => {
  assert.equal(v2.load(baseFiles()).ok, true);
});

test('every suggested source is accepted on a fitting screen', () => {
  const shape = { value: { type: 'value', rect: [4, 60, 100, 50] }, count: { type: 'count', rect: [4, 60, 100, 60] },
    list: { type: 'list', rect: [8, 52, 300, 132], row_h: 44 }, para: { type: 'para', rect: [8, 60, 300, 100], line_h: 12, lines: 8 } };
  for (const [type, names] of Object.entries(SUGGEST.source)) {
    assert.ok(names.length > 0, type);
    for (const n of names) assert.ok(okSomewhere(() => [{ ...shape[type], source: n }]), `${type} source ${n}`);
  }
});

test('every suggested action is accepted on a fitting screen (a tap on a button, or on a list)', () => {
  const acts = SUGGEST.action;
  assert.ok(acts.length > 30);
  for (const a of acts) {
    const asButton = okSomewhere(() => [{ ...BTN, on_tap: a }]);
    const asList = okSomewhere(() => [{ type: 'list', rect: [8, 52, 300, 176], row_h: 44, source: 'codex.filtered', on_tap: a }])
      || okSomewhere(() => [{ type: 'list', rect: [8, 52, 300, 176], row_h: 44, source: 'omens.rows', on_tap: a }])
      || okSomewhere(() => [{ type: 'list', rect: [8, 52, 300, 176], row_h: 44, source: 'files.rows', on_tap: a }]);
    assert.ok(asButton || asList, `action ${a}`);
  }
  assert.ok(acts.includes('open') && acts.includes('select'));
});

test('every mode the loader lists for a screen (and its "!" form) is accepted by `when` there', () => {
  const r = v2.load(baseFiles());
  let seen = 0;
  r.screens.forEach((sc, i) => {
    if (!SCREENS.includes(sc.id)) return;
    for (const m of v2.modes(i)) { seen++; for (const w of [m, '!' + m])
      assert.deepEqual(onScreen(sc.id, { type: 'text', rect: [4, 60, 40, 20], text: 'X', when: w }), [], `${sc.id} ${w}`); }
  });
  assert.ok(seen > 0);
});

test('suggestions(): by entry, screen list and engine', () => {
  const ctx = { screens: ['scan', 'menu'], engine: 'omens', modes: ['omens.detail'] };
  const e = (type, key) => PROPS[type].find((x) => x.key === key);
  assert.deepEqual(suggestions('value', e('value', 'source'), ctx), SUGGEST.source.value);
  const act = suggestions('button', e('button', 'on_tap'), ctx);
  assert.ok(act.includes('go:scan') && act.includes('go:menu') && act.includes('back') && !act.includes('go:detail'));
  assert.ok(!suggestions('button', e('button', 'on_tap'), ctx).includes('open'), 'open and select are for lists');
  assert.ok(suggestions('list', e('list', 'on_tap'), ctx).includes('open'));
  assert.ok(suggestions('text', e('text', 'when'), ctx).includes('!omens.detail'));
  assert.deepEqual(suggestions('text', e('text', 'when'), { screens: [] }), [], 'no modes from the loader: none suggested');
  assert.deepEqual(suggestions('text', e('text', 'when'), { engine: 'omens' }), [], 'no JS mode table to fall back on');
  assert.deepEqual(suggestions('text', e('text', 'text'), ctx), []);
});

test('`band` is suggested for ink on the detail screen only, and the loader agrees', () => {
  const ink = PROPS.text.find((x) => x.key === 'ink');
  assert.deepEqual(suggestions('text', ink, { engine: 'detail' }), ['band']);
  assert.deepEqual(suggestions('text', ink, { engine: 'scan' }), []);
  assert.deepEqual(onScreen('detail', { type: 'text', rect: [4, 60, 40, 20], text: 'X', ink: 'band' }), []);
  assert.ok(onScreen('scan', { type: 'text', rect: [4, 60, 40, 20], text: 'X', ink: 'band' }).length > 0);
  assert.deepEqual(suggestions('text', PROPS.text.find((x) => x.key === 'bg'), { engine: 'detail' }), []);
});

test('go:<screen> is accepted for the screens a theme has', () => {
  assert.deepEqual(onScreen('scan', { ...BTN, on_tap: 'go:menu' }), []);
});

// ---- sub-forms ----
const spec = (n) => FORMS[n];
test('form specs: every form entry names a form; every subfield has a label and kind', () => {
  for (const [t, list] of Object.entries(PROPS)) for (const p of list) if (p.form) assert.ok(formFor(t, p), `${t}.${p.key}`);
  assert.deepEqual(['underline', 'pressed', 'selected', 'disabled', 'tones', 'frame', 'scrollbar', 'inks'].map((k) => PROPS.text.concat(PROPS.button, PROPS.value, PROPS.list, PROPS.map).find((p) => p.key === k).form).every(Boolean), true);
  for (const s of [...Object.values(FORMS), ...['map', 'chart', 'touchpad'].map((t) => formFor(t, PROPS[t].find((p) => p.key === 'inks')))])
    for (const f of s) assert.ok(f.label && ['int', 'colour', 'enum', 'art'].includes(f.kind), f.k);
  assert.deepEqual(formFor('map', PROPS.map[0]).map((f) => f.k), ['panel', 'edge', 'grid', 'ring', 'text', 'dim']);
  assert.deepEqual(formFor('touchpad', PROPS.touchpad.find((p) => p.key === 'inks')).map((f) => f.k), ['edge', 'cross', 'dot']);
});

test('formFromTexts builds the object the loader takes; blank subfields are left out; all blank removes the key', () => {
  assert.deepEqual(formFromTexts(spec('underline'), { y: '12', ink: 'red', when: '', x: '', w: '' }), { value: { y: 12, ink: 'red' } });
  assert.deepEqual(formFromTexts(spec('underline'), { y: '12', ink: ' #aabbcc ', when: 'selected', x: '2', w: '30' }), { value: { y: 12, ink: '#aabbcc', when: 'selected', x: 2, w: 30 } });
  assert.deepEqual(formFromTexts(spec('tones'), {}), { value: undefined });
  assert.deepEqual(formFromTexts(spec('look'), { bg: 'edge' }), { value: { bg: 'edge' } });
  assert.deepEqual(formFromTexts(spec('scrollbar'), { x: '-6', w: '4', track: '', thumb: 'witch' }), { value: { x: -6, w: 4, thumb: 'witch' } });
  assert.match(formFromTexts(spec('underline'), { y: 'abc' }).error, /whole number/);
  assert.equal(formFromTexts(spec('underline'), { y: 'abc' }).key, 'y');
});

test('frame: art and the four slice numbers, all or none of the numbers', () => {
  assert.deepEqual(formFromTexts(spec('frame'), { art: 'a.art', l: '2', t: '2', r: '3', b: '4' }), { value: { art: 'a.art', slice: [2, 2, 3, 4] } });
  assert.deepEqual(formFromTexts(spec('frame'), { art: 'a.art' }), { value: { art: 'a.art' } });
  assert.match(formFromTexts(spec('frame'), { art: 'a.art', l: '2', t: '2' }).error, /all four/);
  assert.deepEqual(formToTexts(spec('frame'), { art: 'a.art', slice: [1, 2, 3, 4] }), { art: 'a.art', l: '1', t: '2', r: '3', b: '4' });
});

test('formToTexts and formFromTexts round-trip; formFits refuses what the form would drop', () => {
  for (const [n, v] of [['underline', { y: 3, ink: 'red', when: 'on', x: 1, w: 9 }], ['tones', { good: 'green', alert: '#ff0000' }], ['scrollbar', { x: -6, w: 4 }], ['frame', { art: 'a.art', slice: [1, 1, 1, 1] }]]) {
    assert.ok(formFits(spec(n), v), n);
    assert.deepEqual(formFromTexts(spec(n), formToTexts(spec(n), v)), { value: v }, n);
  }
  assert.equal(formFits(spec('underline'), { y: 3, zzz: 1 }), false);       // an unknown key stays in the raw box
  assert.equal(formFits(spec('underline'), { y: 'low' }), false);            // a value the widgets cannot show
  assert.equal(formFits(spec('frame'), { art: 'a', slice: [1, 2] }), false);
  assert.equal(formFits(spec('underline'), [1]), false);
  assert.equal(formFits(spec('underline'), undefined), true);                // nothing set: the form is empty
  assert.equal(formFits(spec('underline'), null), false);
});

// ---- role colours ----
test('roleColours(palette 0) equals the UMBRAVOX row of ui/palette.cpp, in the order of ROLES', () => {
  const src = fs.readFileSync(path.join(ROOT, 'ui/palette.cpp'), 'utf8');
  const a = src.indexOf('{   "UMBRAVOX"'), b = src.indexOf('{   "CVLT', a);
  const all = [...src.slice(a, b).matchAll(/rgb\(0x([0-9A-Fa-f]{2}),0x([0-9A-Fa-f]{2}),0x([0-9A-Fa-f]{2})\)/g)].map((m) => [1, 2, 3].map((i) => parseInt(m[i], 16)));
  assert.equal(all.length, 24);                                              // 20 roles + the 4 ramp anchors (after liveHi)
  const want = [...all.slice(0, 15), ...all.slice(19)];
  const got = v2.roleColours(0);
  assert.deepEqual(got.map((r) => r.role), ROLES);
  want.forEach(([r, g, bl], i) => {
    assert.equal(got[i].rgb565, ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3), ROLES[i]);
    assert.match(got[i].css, /^#[0-9a-f]{6}$/);
  });
  assert.notDeepEqual(v2.roleColours(1).map((r) => r.css), got.map((r) => r.css), 'another palette gives other colours');
  assert.deepEqual(v2.roleColours(999), []);
});
