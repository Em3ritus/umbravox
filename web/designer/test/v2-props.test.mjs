// Designer 2.0 stage (b2b), task 2: the property table (web/designer/v2/js/props.js) agrees with docs/v2/format.md
// (both directions, per block type) and with the device loader (every key is taken, and no other key is).
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { COMMON, TEXT_KEYS, PROPS, CELL_PROPS } from '../v2/js/props.js';
import { NEW_BLOCK, insertIndex } from '../v2/js/newblock.js';
import { loadModule, walk } from './_v2wasm.mjs';
import { buildVideo } from '../js/radarvideo.js';

const DOC = fs.readFileSync(path.join(ROOT, 'docs/v2/format.md'), 'utf8');
const TYPES = ['text', 'value', 'picture', 'button', 'group', 'count', 'badge', 'channel', 'radar', 'spectrum', 'list', 'para', 'map', 'chart', 'touchpad', 'seal', 'em3', 'alert'];
const names = (list) => list.map((p) => p.key).sort();
const set = (a) => [...new Set(a)].sort();

test('table shape: every type, unique keys, kinds, ranges, help, samples', () => {
  assert.deepEqual(Object.keys(PROPS).sort(), TYPES.slice().sort());
  const KINDS = ['int', 'colour', 'text', 'enum', 'art', 'font', 'video', 'source', 'json'];
  for (const [t, list] of Object.entries(PROPS)) {
    assert.equal(new Set(names(list)).size, list.length, `${t}: duplicate key`);
    for (const p of list) {
      assert.ok(KINDS.includes(p.kind), `${t}.${p.key}: kind ${p.kind}`);
      assert.ok(p.help && !p.help.includes('\n'), `${t}.${p.key}: help is one line`);
      assert.ok('sample' in p, `${t}.${p.key}: sample`);
      if (p.kind === 'int') assert.ok(Number.isInteger(p.min) && Number.isInteger(p.max) && p.min <= p.max, `${t}.${p.key}: range`);
      if (p.kind === 'enum') assert.ok(p.values && p.values.length > 1 && p.values.includes(p.sample), `${t}.${p.key}: values`);
    }
  }
});

// ---- the doc check -------------------------------------------------------------------------------------------------
// Backticked lower-case key names outside parentheses (a key's own explanation, with its values, sits in parentheses).
function stripParens(s) {
  let out = '', depth = 0;
  for (const ch of s) { if (ch === '(') depth++; else if (ch === ')') depth = Math.max(0, depth - 1); else if (!depth) out += ch; }
  return out;
}
const keysIn = (s) => set([...stripParens(s).matchAll(/`([a-z][a-z_0-9]*)`/g)].map((m) => m[1]));
const between = (from, to) => {
  const a = DOC.indexOf(from);
  assert.ok(a >= 0, `doc has "${from}"`);
  const b = DOC.indexOf(to, a + from.length);
  assert.ok(b > a, `doc has "${to}" after "${from}"`);
  return DOC.slice(a + from.length, b);
};
const sentenceAfter = (region, re) => { const m = region.match(re); assert.ok(m, `doc sentence ${re}`); return m[1]; };

const docCommon = keysIn(between('Common optional keys:', 'Unknown keys are refused'));
const docText = keysIn(between('Text keys:', 'Strings: printable'));
// The Blocks table row of a type: its keys column, and whether it says "+ text keys".
function row(type) {
  const t = between('| type | keys | notes |', '\nText keys:');
  for (const line of t.split('\n')) {
    const cells = line.split('|').map((c) => c.trim());
    if (cells.length < 4 || !cells[1].includes('`' + type + '`')) continue;
    return { keys: cells[2], text: /\+ text keys/.test(cells[2]), see: /see /.test(cells[2]) };
  }
  throw new Error('no table row for ' + type);
}
const scanKeys = (type) => {
  const t = between('| type | keys | size | draws |', '\nAll take the common keys');
  const line = t.split('\n').find((l) => l.split('|')[1] && l.split('|')[1].trim() === '`' + type + '`');
  assert.ok(line, `scan table row ${type}`);
  return keysIn(line.split('|')[2]);
};
const list = (type) => PROPS[type];

// Keys the doc names for a type: its row, the text keys when it says so, the common keys, and what its section adds.
function docKeys(type) {
  const r = ['map', 'chart', 'touchpad', 'seal', 'em3', 'count', 'badge', 'channel', 'radar', 'spectrum'].includes(type) ? null : row(type);
  let keys = [];
  if (['count', 'badge', 'channel', 'radar', 'spectrum'].includes(type)) keys = [...docCommon, ...scanKeys(type)];
  else if (type === 'map') keys = keysIn(sentenceAfter(between('### The map block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'chart') keys = keysIn(sentenceAfter(between('### The chart block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'seal') keys = keysIn(sentenceAfter(between('### The seal block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'em3') keys = keysIn(sentenceAfter(between('### The em3 block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'alert') keys = keysIn(sentenceAfter(between('### The alert block', '\n- `rite`'), /It takes (.*?) only/s));
  else if (type === 'touchpad') keys = keysIn(sentenceAfter(between('**The touchpad block.**', '\n```'), /It takes (.*?) only/s));
  else {
    keys = [...docCommon, ...keysIn(r.keys.replace(/\+ text keys/, '')), ...(r.text ? docText : [])];
    if (type === 'value') keys.push(...keysIn(between('- `value`:', '- `button`:')).filter((k) => k === 'clip'));   // the bullet adds clip
    if (type === 'button') keys.push(...keysIn(between('- `button`:', 'Colours:')).filter((k) => ['edge', 'disabled', 'icon', 'pressed', 'selected'].includes(k)));
    if (type === 'para') {   // "a para takes no `on_tap` or `on_hold`": the Para blocks section takes them back from the common keys
      assert.match(between('Lines never draw outside the rect.', '```json'), /A para takes no `on_tap` or `on_hold`/);
      keys = keys.filter((k) => k !== 'on_tap' && k !== 'on_hold');
      keys.push(...keysIn(between('Keys: `line_h`', 'A para\'s `fit`').replace(/^/, '`line_h`')));
    }
    if (type === 'list') {   // "a list has no `on_hold`": the Lists section takes it back from the common keys
      assert.match(between('### Lists (stages 4 and 4b)', '| source | fields |'), /a list has no `on_hold`/);
      keys = keys.filter((k) => k !== 'on_hold');
    }
    if (type === 'list') keys.push(...keysIn(between('### Lists (stages 4 and 4b)', '| source | fields |')).filter((k) => ['ink2', 'empty_y2', 'scrollbar', 'row_h', 'rows'].includes(k)));
  }
  return set(keys.filter((k) => k !== 'type' && k !== 'rect'));
}

test('the doc names the common and text keys the table has', () => {
  assert.deepEqual(names(COMMON), docCommon);
  assert.deepEqual(names(TEXT_KEYS), docText);
});

for (const type of TYPES) {
  test(`doc check: ${type} keys equal the table's (both directions)`, () => {
    const doc = docKeys(type), table = names(list(type));
    assert.deepEqual(doc.filter((k) => !table.includes(k)), [], `${type}: named in the doc, missing from the table`);
    assert.deepEqual(table.filter((k) => !doc.includes(k)), [], `${type}: in the table, not named in the doc`);
  });
}

// ---- the loader check ----------------------------------------------------------------------------------------------
let v2;
before(async () => { v2 = createV2(await loadModule()); });

const dec = new TextDecoder(), enc = new TextEncoder();
const BASE = path.join(ROOT, 'docs/v2/examples/blocks-demo');
const makeArt = (w, h) => {
  const d = [0x55, 0x56, 0x41, 0x52, 1, 0, w & 255, w >> 8, h & 255, h >> 8, 1, 0, 4, 0, 0, 0];
  for (const c of [0x0000, 0xF800, 0x07E0, 0x001F]) d.push(c & 255, c >> 8);
  d.push(100, 0);
  const px = new Array(Math.ceil((w * h) / 2)).fill(0);
  for (let i = 0; i < w * h; i++) { const x = i % w, v = x === 0 ? 0 : (((x + (i / w | 0)) % 3) + 1); px[i >> 1] |= i & 1 ? v : v << 4; }
  return Buffer.from([...d, ...px]);
};
const makeFont = () => {   // sim/fontfix.h: a valid h=8 font of 95 glyphs, all empty
  const f = [0x55, 0x56, 0x46, 0x4E, 1, 8, 7, 32, 95, 0, 0, 0];
  for (let i = 0; i < 95; i++) f.push(4, 0, 0, 0);
  return Buffer.from(f);
};
const makeVideo = (w, h) => buildVideo([new Uint8Array(w * h).fill(3), new Uint8Array(w * h).fill(9)], Uint8Array.from({ length: 32 }, (_, i) => i * 7), w, h);
// Layer 2's alert keys need a video on the block (the loader: "in and out need a video", "words need a video").
const NEEDS_VIDEO = ['in', 'in_ms', 'out', 'out_ms', 'words'];
const baseFiles = () => {
  const m = new Map(Object.entries(walk(BASE)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
  const put = (p, b) => m.set(p, { bytes: new Uint8Array(b), size: b.length });
  const th = JSON.parse(dec.decode(m.get('theme.json').bytes));
  th.art = ['a.art']; th.fonts = ['f.fnt']; th.videos = ['v.vid'];
  put('theme.json', Buffer.from(JSON.stringify(th)));
  put('art/a.art', makeArt(60, 50)); put('fonts/f.fnt', makeFont());
  put('video/v.vid', makeVideo(170, 108));   // the new alert block's rect (newblock.js 340x216) halved
  return m;
};
// Where each type's block is added (the screen whose engine takes it) and the rect and keys it needs.
const HOST = { list: 'codex', para: 'omens', map: 'domain', chart: 'detail', touchpad: 'aspect', seal: 'scan', alert: 'scan' };
const WHEN = { menu: 'labels.brand', scan: 'labels.brand', codex: 'labels.brand', omens: 'omens.detail', domain: 'domain.empty', detail: 'detail.page0', aspect: 'aspect.pad' };
const SAMPLE = { 'list.on_tap': 'open' };   // a list's tap must be open (or select on Files)
const SCAN = ['count', 'badge', 'channel', 'radar', 'spectrum'];
const ONE = ['radar', 'list', 'para', 'map', 'chart', 'touchpad', 'seal', 'alert'];
// Where each type's base block sits (its size and keys are newblock.js's).
const POS = {
  text: [0, 60], value: [0, 60], picture: [0, 60], button: [0, 60], group: [0, 60], count: [0, 60], badge: [0, 60], channel: [0, 60],
  radar: [0, 60], spectrum: [0, 60], list: [8, 52], para: [8, 60], map: [8, 52], chart: [8, 52], touchpad: [88, 84], seal: [136, 56], em3: [0, 0], alert: [124, 52],
};
const BASEBLOCK = Object.fromEntries(Object.entries(NEW_BLOCK).filter(([t]) => t in POS).map(([t, { w, h, at, ...keys }]) => [t, { rect: [...POS[t], w, h], ...keys }]));
// Load the demo theme with one block of `type` carrying `extra`; the loader's problems naming that block (or an unknown key).
function trial(type, extra) {
  const files = baseFiles();
  const sid = HOST[type] || (SCAN.includes(type) ? 'scan' : 'menu'), p = `screens/${sid}.json`;
  const f = JSON.parse(dec.decode(files.get(p).bytes));
  if (ONE.includes(type)) f.blocks = f.blocks.filter((b) => b.type !== type);   // one per screen: swap the demo's own
  // the demo's scan ends with its alert block, and nothing may follow (cover) it: a block under test goes in where the editor puts it
  const item = insertIndex(f.blocks, type);   // the editor's own place (newblock.js insertIndex)
  const needs = type === 'alert' && Object.keys(extra).some((k) => NEEDS_VIDEO.includes(k)) && !('video' in extra) ? { video: 'v.vid' }
    : type === 'alert' && 'font' in extra && !('rite' in extra) ? { rite: 'seance' } : {};   // the loader: "font needs the seance rite"
  f.blocks.splice(item, 0, { type, ...BASEBLOCK[type], ...needs, ...extra });
  const b = enc.encode(JSON.stringify(f));
  files.set(p, { bytes: b, size: b.length });
  const r = v2.load(files);
  return { ok: r.ok, mine: r.problems.filter((q) => q.file === p && q.item === item), all: r.problems, why: r.why };
}

for (const type of TYPES) {
  test(`loader check: ${type} takes each table key (${PROPS[type].map((p) => p.key).join(' ')})`, () => {
    for (const p of PROPS[type]) {
      const r = trial(type, { [p.key]: p.key === 'when' && type === 'seal' ? '!scan.alert' : p.key === 'when' && type !== 'alert' ? WHEN[HOST[type] || (SCAN.includes(type) ? 'scan' : 'menu')] : `${type}.${p.key}` in SAMPLE ? SAMPLE[`${type}.${p.key}`] : p.sample });
      // `when` takes a mode of its own screen's engine; scan and codex have no mode a block could name, so its answer is that refusal.
      if (p.key === 'when' && r.mine.length && (SCAN.includes(type) || type === 'list')) { assert.match(r.mine[0].reason, /needs the \w+ screen/); continue; }
      assert.deepEqual(r.mine, [], `${type}.${p.key} = ${JSON.stringify(p.sample)} was refused: ${JSON.stringify(r.mine)}`);
      assert.ok(!r.all.some((q) => /unknown key/.test(q.reason)), `${type}.${p.key}: ${r.why}`);
    }
  });
  test(`loader check: ${type} refuses a made-up key and every key of another type`, () => {
    const r = trial(type, { zzz_made_up: 1 });
    assert.equal(r.ok, false);
    assert.ok(r.all.some((q) => /unknown key "zzz_made_up"/.test(q.reason)), JSON.stringify(r.all));
    const mine = new Set(names(PROPS[type]));
    const others = new Map();
    for (const l of Object.values(PROPS)) for (const p of l) if (!mine.has(p.key) && !others.has(p.key)) others.set(p.key, p.sample);
    for (const [k, sample] of others) {
      const t = trial(type, { [k]: sample });
      // a list's on_hold is a rule of its own ("a list cannot have on_hold"), not an unknown key
      if (type === 'list' && k === 'on_hold') { assert.ok(t.all.some((q) => /list cannot have on_hold/.test(q.reason))); continue; }
      assert.ok(t.all.some((q) => q.reason.includes(`unknown key "${k}"`)), `${type} should refuse ${k} as unknown, got ${JSON.stringify(t.mine)}`);
    }
  });
}

// ---- ranges: the loader accepts min and max of every int entry and refuses min-1 and max+1 ----
// A tall list overlaps a demo block's tap: that is geometry, not the range, so it does not count against the value.
const rangeReasons = (r) => r.mine.map((q) => q.reason).filter((x) => !/overlaps block \d+'s tap/.test(x));
for (const type of TYPES) {
  test(`loader check: ${type} int ranges match the table`, () => {
    for (const p of PROPS[type].filter((x) => x.kind === 'int')) {
      const host = HOST[type] || (SCAN.includes(type) ? 'scan' : 'menu');
      for (const [v, want] of [[p.min, true], [p.max, true], [p.min - 1, false], [p.max + 1, false]]) {
        // some ranges are also bounded by the block's own size: give the block room so only the range decides
        const room = p.key === 'text_x' || p.key === 'text_y' ? { rect: [8, 60, 300, 150] } : (p.key === 'empty_y' || p.key === 'empty_y2') && v > 150 ? { rect: [8, 52, 300, 268] } : p.key === 'row_h' ? { rect: [8, 52, 300, v <= 12 ? 96 : 200] } : {};
        const r = trial(type, { ...room, [p.key]: v });
        assert.equal(rangeReasons(r).length === 0, want, `${type}.${p.key} = ${v} (${host}): ${JSON.stringify(rangeReasons(r))}`);
      }
    }
  });
}

// ---- CELL_PROPS (stage c2, task 5): the row-cell keys of the "Lists" section ---------------------------------------
test('CELL_PROPS: the keys docs/v2/format.md names for a row cell, in the entry form of PROPS', () => {
  const sect = between('### Lists (stages 4 and 4b)', '`scrollbar`:');
  for (const p of CELL_PROPS) {
    assert.ok(sect.includes('`' + p.key + '`'), `Lists section names ${p.key}`);
    assert.ok(p.help && !p.help.includes('\n') && 'sample' in p, `${p.key}: help and sample`);
  }
  assert.deepEqual(names(CELL_PROPS), 'field when skip_first ink off scale fit wrap align before gap'.split(' ').sort());
  assert.equal(new Set(names(CELL_PROPS)).size, CELL_PROPS.length);
});

// ---- task 7: modes ----
import { suggestions as sugg7 } from '../v2/js/props.js';
test('when suggestions come from the screen\'s modes (ctx.modes), each with its ! form', () => {
  const when = PROPS.text.find((x) => x.key === 'when');
  assert.deepEqual(sugg7('text', when, { modes: ['omens.detail'] }), ['omens.detail', '!omens.detail']);
  assert.deepEqual(sugg7('text', when, { modes: [], engine: 'omens' }), []);
});

// ---- alerts-v2, task 7: the alert block ----
import { createEditor } from '../v2/js/editor.js';
import { fieldsFor } from '../v2/js/panel.js';
const RITES = ['supernova', 'vortex', 'comet', 'lockon', 'ward', 'summon', 'seance', 'sigil'];
const blankEd = () => createEditor(new Map(Object.entries(walk(path.join(ROOT, 'docs/v2/examples/blank'))).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }])), v2);
const scanJson = (ed) => JSON.parse(dec.decode(ed.files().get('screens/scan.json').bytes));
test('alert: the table has when, rite (theme\'s choice + eight), the seance\'s font, clip (a picture) and layer 2\'s video keys; no colour keys', () => {
  assert.deepEqual(names(PROPS.alert), ['clip', 'font', 'in', 'in_ms', 'out', 'out_ms', 'rite', 'video', 'when', 'words']);
  const fx = ['cut', 'bleed', 'runerain', 'hexdecode', 'cascade', 'sigil', 'tube', 'possession', 'burn', 'invocation', 'gibson'];
  for (const k of ['in', 'out']) { const p = PROPS.alert.find((x) => x.key === k); assert.equal(p.kind, 'enum'); assert.deepEqual(p.values.slice().sort(), fx.slice().sort(), k); }
  for (const k of ['in_ms', 'out_ms']) { const p = PROPS.alert.find((x) => x.key === k); assert.equal(p.min, 100); assert.equal(p.max, 3000); assert.equal(p.slider, true, k); }
  assert.equal(PROPS.alert.find((x) => x.key === 'video').kind, 'video');
  const rite = PROPS.alert.find((p) => p.key === 'rite'), clip = PROPS.alert.find((p) => p.key === 'clip');
  assert.deepEqual(rite.values, RITES); assert.equal(rite.kind, 'enum');
  assert.equal(clip.kind, 'art');
  assert.equal(PROPS.alert.find((p) => p.key === 'when').sample, 'scan.alert.low');
});
test('alert: props round-trip an alert block unchanged', () => {
  const ed = blankEd(), s = ed.result.screens.findIndex((x) => x.id === 'scan');
  assert.equal(ed.addBlock(s, 'alert').ok, true);
  const k = ed.blocks(s).findIndex((b) => b.label.startsWith('alert'));
  assert.ok(k >= 0);
  for (const rite of RITES.filter((r) => r !== 'sigil')) assert.equal(ed.setKey(s, k, 'rite', rite).ok, true, rite);
  assert.equal(ed.setKey(s, k, 'rite', 'sigil').ok, false, 'at any level that means HIGH too, where the sigil needs the whole screen');
  assert.equal(ed.setKey(s, k, 'rite', 'comet').ok, true);
  const before = JSON.stringify(scanJson(ed));
  const item = scanJson(ed).blocks.at(-1);
  assert.deepEqual(item, { type: 'alert', rect: [124, 52, 340, 216], when: 'scan.alert', rite: 'comet' });
  const f = fieldsFor('alert', item);
  assert.deepEqual(f.map((x) => [x.key, x.value]).filter(([, v]) => v !== '' && v !== undefined).sort(), [['rite', 'comet'], ['when', 'scan.alert']]);
  for (const x of f) if (x.value !== '') assert.equal(ed.setKey(s, k, x.key, x.value).changed, false, `${x.key} set to what it is`);
  assert.equal(JSON.stringify(scanJson(ed)), before);
  assert.equal(ed.setKey(s, k, 'rite', undefined).ok, true);   // theme's choice: the key goes
  assert.equal('rite' in scanJson(ed).blocks.at(-1), false);
});
test('alert: props round-trip a video block with in, in_ms, out, out_ms and words unchanged', () => {
  const ed = blankEd(), s = ed.result.screens.findIndex((x) => x.id === 'scan');
  assert.equal(ed.addBlock(s, 'alert').ok, true);
  const k = ed.blocks(s).findIndex((b) => b.label.startsWith('alert'));
  const add = ed.addAsset('video/v.vid', makeVideo(170, 108));
  assert.equal(add.ok, true, add.reason);
  assert.deepEqual(JSON.parse(dec.decode(ed.files().get('theme.json').bytes)).videos, ['v.vid'], 'listed in theme.json "videos"');
  const words = { eye: { rect: [278, 60, 32, 32] }, name: { rect: [132, 100, 300, 24] }, why: { rect: [132, 130, 300, 12] }, device: { rect: [132, 146, 300, 12], plate: true }, conf: { rect: [132, 162, 300, 20] } };
  const want = { video: 'v.vid', in: 'invocation', in_ms: 1600, out: 'bleed', out_ms: 900, words };
  for (const [key, v] of Object.entries(want)) { const r = ed.setKey(s, k, key, v); assert.equal(r.ok, true, `${key}: ${r.reason}`); }
  const before = JSON.stringify(scanJson(ed));
  const item = scanJson(ed).blocks.at(-1);
  assert.deepEqual(item, { type: 'alert', rect: [124, 52, 340, 216], when: 'scan.alert', ...want });
  const f = fieldsFor('alert', item);
  for (const [key, v] of Object.entries(want)) assert.deepEqual(f.find((x) => x.key === key).value, v, key);
  for (const x of f) if (x.value !== undefined) assert.equal(ed.setKey(s, k, x.key, x.value).changed, false, `${x.key} set to what it is`);
  assert.equal(JSON.stringify(scanJson(ed)), before);
  assert.equal(ed.setKey(s, k, 'rite', 'comet').ok, false, 'a rite with a video: the loader refuses');
  assert.equal(ed.removeAsset('video/v.vid').ok, false, 'a used video cannot be removed');
});
test('alert: the loader judges when, rite with clip, and the size floor', () => {
  const ed = blankEd(), s = ed.result.screens.findIndex((x) => x.id === 'scan');
  ed.addBlock(s, 'alert');
  const k = ed.blocks(s).findIndex((b) => b.label.startsWith('alert'));
  const low = ed.setKey(s, k, 'when', 'scan.alert.low');
  assert.equal(low.ok, false); assert.match(low.reason, /no alert block shows at/);
  assert.equal(ed.setKey(s, k, 'when', 'scan.alert.high').ok, false);
  assert.equal(ed.setKey(s, k, 'clip', 'nothing.art').ok, false);
  const small = ed.setRect(s, k, [124, 52, 100, 60]);
  assert.equal(small.ok, false); assert.match(small.reason, /too small/);
  assert.equal(scanJson(ed).blocks.at(-1).when, 'scan.alert');
});

// ---- alerts layer 2, Task 10: the Words section's starting place and the stage's line rects ----
import { defaultWords } from '../v2/js/alertwords.js';
test('alert words: the designer\'s first layout is one the loader takes; line rects move with the block; the stage frame', () => {
  const ed = blankEd(), s = ed.result.screens.findIndex((x) => x.id === 'scan');
  ed.addBlock(s, 'alert');
  const k = ed.blocks(s).findIndex((b) => b.label.startsWith('alert'));
  assert.equal(ed.addAsset('video/v.vid', makeVideo(170, 108)).ok, true);
  assert.equal(ed.setKey(s, k, 'video', 'v.vid').ok, true);
  assert.deepEqual(ed.wordsOf(s, k).lines, [], 'no words yet');
  const w = defaultWords([124, 52, 340, 216], (l) => v2.lineMin(l, -1));
  const r = ed.setKey(s, k, 'words', w);
  assert.equal(r.ok, true, r.reason);
  const got = ed.wordsOf(s, k);
  assert.deepEqual(got.lines.map((l) => l.line).sort(), ['conf', 'device', 'eye', 'name', 'why']);
  assert.deepEqual(got.off, [0, 0], 'a top-level block: the stage frame is the file\'s');
  // a line dragged on the stage: stored in the block's frame; too small: the loader's reason, nothing changes
  const name = got.lines.find((l) => l.line === 'name');
  assert.equal(ed.setWordRect(s, k, 'name', [name.rect[0], name.rect[1], name.rect[2] - 10, name.rect[3]]).ok, true);
  const min = v2.lineMin('name', -1);
  const small = ed.setWordRect(s, k, 'name', [name.rect[0], name.rect[1], min.w - 1, name.rect[3]]);
  assert.equal(small.ok, false); assert.match(small.reason, new RegExp(`words name too small \\(min ${min.w}x${min.h}\\)`));
  assert.equal(ed.setWordPlate(s, k, 'why', true).ok, true);
  assert.equal(scanJson(ed).blocks.at(-1).words.why.plate, true);
  assert.equal(ed.setWordPlate(s, k, 'why', false).ok, true);
  assert.equal('plate' in scanJson(ed).blocks.at(-1).words.why, false);
  // moving the block moves its lines (they are in the block's frame)
  const before = scanJson(ed).blocks.at(-1).words.eye.rect;
  assert.equal(ed.setRect(s, k, [120, 48, 340, 216]).ok, true);
  assert.deepEqual(scanJson(ed).blocks.at(-1).words.eye.rect, [before[0] - 4, before[1] - 4, before[2], before[3]]);
  // a full-screen block: the first layout fits too
  const full = defaultWords([0, 0, 480, 320], (l) => v2.lineMin(l, -1));
  for (const [l, v] of Object.entries(full)) assert.ok(v.rect[0] >= 0 && v.rect[1] >= 0 && v.rect[0] + v.rect[2] <= 480 && v.rect[1] + v.rect[3] <= 320, l);
});
