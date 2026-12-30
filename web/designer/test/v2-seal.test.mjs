// GRIMOIRE task 7: the designer offers the seal block (docs/v2/format.md "The seal block"): a "seal" entry for the scan
// screen only, its six inks, a square-locked resize, and the loader's own refusals reaching the panel as written.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { NEW_BLOCK } from '../v2/js/newblock.js';
import { PROPS } from '../v2/js/props.js';
import { formFor, fieldsFor, FORMS } from '../v2/js/panel.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });

const dec = new TextDecoder();
const filesOf = (dir) => new Map(Object.entries(walk(path.join(ROOT, dir))).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const blankEd = () => createEditor(filesOf('docs/v2/examples/blank'), v2);
const builtinEd = () => createEditor(filesOf('ui/v2/builtin'), v2);
const idx = (ed, id) => ed.result.screens.findIndex((x) => x.id === id);
const screenJson = (ed, id) => JSON.parse(dec.decode(ed.files().get(`screens/${id}.json`).bytes));
const sealOf = (ed, id) => screenJson(ed, id).blocks.find((b) => b.type === 'seal');
const sealK = (ed, s) => ed.blocks(s).findIndex((b) => b.label.startsWith('seal'));

test('the new-block entry: a square seal in the loader\'s 120 to 300 range', () => {
  const n = NEW_BLOCK.seal;
  assert.ok(n, 'NEW_BLOCK.seal');
  assert.equal(n.w, n.h);
  assert.ok(n.w >= 120 && n.w <= 300);
  assert.ok(Array.isArray(n.at) && n.at.length === 2, 'it goes where the radar sits, not in a free spot');
});

test('the scan screen offers Seal and inserts the default rect; one per screen', () => {
  const ed = blankEd(), s = idx(ed, 'scan');
  assert.deepEqual(ed.canAdd(s, 'seal'), { ok: true, reason: '' });
  assert.equal(ed.addBlock(s, 'seal').ok, true);
  const n = NEW_BLOCK.seal;
  assert.deepEqual(sealOf(ed, 'scan'), { type: 'seal', rect: [...n.at, n.w, n.h] });
  const again = ed.canAdd(s, 'seal');
  assert.equal(again.ok, false);
  assert.match(again.reason, /more than one seal/);
});

test('the mesh screen does not offer Seal: the loader\'s refusal reads as written', () => {
  const ed = blankEd(), s = idx(ed, 'mesh');
  const c = ed.canAdd(s, 'seal');
  assert.equal(c.ok, false);
  assert.match(c.reason, /seal needs the scan screen/);
  assert.equal(ed.addBlock(s, 'seal').ok, false);
  assert.equal(sealOf(ed, 'mesh'), undefined);
});

test('the props panel shows when and the six inks, in the loader\'s order', () => {
  assert.deepEqual(PROPS.seal.map((p) => p.key).sort(), ['inks', 'when']);
  const inks = PROPS.seal.find((p) => p.key === 'inks');
  assert.equal(inks.form, 'inks');
  assert.deepEqual(formFor('seal', inks).map((f) => f.k), ['ground', 'bone', 'ember', 'blood', 'ash', 'violet']);
  for (const f of formFor('seal', inks)) assert.equal(f.kind, 'colour');
  assert.ok(PROPS.seal.every((p) => p.label && p.group));
  assert.ok(fieldsFor('seal', { type: 'seal', rect: [136, 56, 208, 208] }).some((f) => f.key === 'inks'));
  assert.deepEqual(FORMS.look.map((x) => x.k), ['bg', 'ink', 'edge']);   // the six inks are the seal's own form, not one of the shared ones
  assert.equal(FORMS.inks, undefined);
});

test('inks are set through the editor; a name outside the six is refused with the loader\'s words', () => {
  const ed = blankEd(), s = idx(ed, 'scan');
  ed.addBlock(s, 'seal');
  const k = sealK(ed, s);
  assert.ok(k >= 0);
  assert.equal(ed.setKey(s, k, 'inks', { ember: 'liveHi', violet: '#8844cc' }).ok, true);
  assert.deepEqual(sealOf(ed, 'scan').inks, { ember: 'liveHi', violet: '#8844cc' });
  const bad = ed.setKey(s, k, 'inks', { panel: 'panel' });
  assert.equal(bad.ok, false);
  assert.match(bad.reason, /bad inks/);
});

test('clearing every seal ink leaves `inks` out of the theme, not an empty object', () => {
  const ed = blankEd(), s = idx(ed, 'scan');
  ed.addBlock(s, 'seal');
  const k = sealK(ed, s);
  assert.equal(ed.setKey(s, k, 'inks', { ember: 'liveHi' }).ok, true);
  assert.equal(ed.setKey(s, k, 'inks', {}).ok, true);
  assert.equal('inks' in sealOf(ed, 'scan'), false);
  assert.equal(ed.setKeys(s, k, { inks: { ember: 'liveHi' } }).ok, true);
  assert.equal(ed.setKeys(s, k, { inks: {} }).ok, true);
  assert.equal('inks' in sealOf(ed, 'scan'), false);
});

test('resizing keeps w == h: a drag of one side moves the other; a west or north drag keeps the far edge', () => {
  const ed = blankEd(), s = idx(ed, 'scan');
  ed.addBlock(s, 'seal');
  const k = sealK(ed, s), [x, y, w] = sealOf(ed, 'scan').rect;
  assert.equal(ed.setRect(s, k, [x, y, w + 20, w]).ok, true);               // east handle
  assert.deepEqual(sealOf(ed, 'scan').rect, [x, y, w + 20, w + 20]);
  assert.equal(ed.setRect(s, k, [x, y, w + 20, w - 10]).ok, true);          // south handle
  assert.deepEqual(sealOf(ed, 'scan').rect, [x, y, w - 10, w - 10]);
  assert.equal(ed.setRect(s, k, [x - 10, y, w, w - 10]).ok, true);          // west handle: the right edge (x + w - 10) stays
  assert.deepEqual(sealOf(ed, 'scan').rect, [x - 10, y, w, w]);
  assert.equal(ed.setRect(s, k, [x - 10, y + 5, w, w - 5]).ok, true);       // north handle: the bottom edge (y + w) stays
  assert.deepEqual(sealOf(ed, 'scan').rect, [x - 10, y + 5, w - 5, w - 5]);
  assert.equal(ed.setRect(s, k, [x, y, 100, 100]).ok, false);               // under 120: the loader refuses
});

test('other blocks resize freely', () => {
  const ed = blankEd(), s = idx(ed, 'scan');
  const ra = ed.addBlock(s, 'text'); assert.equal(ra.ok, true, ra.reason);
  const k = ed.blocks(s).findIndex((b) => b.label.startsWith('text'));
  const rr = ed.setRect(s, k, [0, 60, 120, 80]); assert.equal(rr.ok, true, rr.reason);
  assert.deepEqual(screenJson(ed, 'scan').blocks.find((b) => b.type === 'text').rect, [0, 60, 120, 80]);
});

// The seal stands where the radar stood (a theme swaps one for the other): the default side is GREEN with a little room.
test('the default seal in place of the built-in radar meters GREEN; bigger squares warn, then go RED', () => {
  const ed = builtinEd(), s = idx(ed, 'scan');
  const r = ed.remove(s, ed.blocks(s).findIndex((b) => b.label.startsWith('radar')));
  assert.equal(r.ok, true, r.reason);
  assert.equal(v2.meter(s, 0).status, 'green', 'the scan screen without its radar');
  assert.equal(ed.addBlock(s, 'seal').ok, true, 'the seal fits the built-in scan screen');
  const k = sealK(ed, s), side = NEW_BLOCK.seal.w, [x, y] = NEW_BLOCK.seal.at;
  assert.equal(v2.meter(s, 0).status, 'green', JSON.stringify(v2.meter(s, 0)));
  for (const [d, want] of [[4, 'amber'], [14, 'amber'], [16, 'red']]) {   // the same centre, a bigger square
    assert.equal(ed.setRect(s, k, [x - d / 2, y - d / 2, side + d, side + d]).ok, true);
    assert.equal(v2.meter(s, 0).status, want, `side ${side + d}`);
  }
});

test('the preview shows GRIMOIRE with its seal awake, and a theme without a seal as before', async () => {
  const { createV2 } = await import('../v2/js/bridge.js');
  const { loadModule, walk } = await import('./_v2wasm.mjs');
  const { ROOT } = await import('./_util.mjs');
  const v2 = createV2(await loadModule());
  const load = (dir) => v2.load(new Map(Object.entries(walk(ROOT + '/' + dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }])));
  const shot = (i, pal) => Buffer.from(v2.render(i, pal).data);
  const plain = load('ui/v2/builtin'), before = shot(plain.start, 0);
  const g = load('docs/v2/examples/grimoire'), pic = v2.render(g.start, 10);
  const [x0, y0, w, h] = JSON.parse(walk(ROOT + '/docs/v2/examples/grimoire')['screens/scan.json']).blocks.find((x) => x.type === 'seal').rect;
  // The core glows red only while nodes are in range; the seeking seal is bone and ash.
  let red = 0;
  for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) { const o = (y * pic.width + x) * 4; if (pic.data[o] > 150 && pic.data[o + 1] < 90 && pic.data[o + 2] < 90) red++; }
  assert.ok(red > 100, `the seal glows (${red} red pixels)`);
  const again = load('ui/v2/builtin');
  assert.ok(shot(again.start, 0).equals(before), 'the built-in preview is unchanged after GRIMOIRE');
});
