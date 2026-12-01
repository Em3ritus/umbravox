// Designer 2.0 stage (b2b), task 2: the property table (web/designer/v2/js/props.js) agrees with docs/v2/format.md
// (both directions, per block type) and with the device loader (every key is taken, and no other key is).
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { COMMON, TEXT_KEYS, PROPS } from '../v2/js/props.js';
import { loadModule, walk } from './_v2wasm.mjs';

const DOC = fs.readFileSync(path.join(ROOT, 'docs/v2/format.md'), 'utf8');
const TYPES = ['text', 'value', 'picture', 'button', 'group', 'count', 'badge', 'channel', 'radar', 'spectrum', 'list', 'para', 'map', 'chart', 'touchpad'];
const names = (list) => list.map((p) => p.key).sort();
const set = (a) => [...new Set(a)].sort();

test('table shape: every type, unique keys, kinds, ranges, help, samples', () => {
  assert.deepEqual(Object.keys(PROPS).sort(), [...TYPES].sort());
  const KINDS = ['int', 'colour', 'text', 'enum', 'art', 'font', 'source', 'json'];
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
  const r = ['map', 'chart', 'touchpad', 'count', 'badge', 'channel', 'radar', 'spectrum'].includes(type) ? null : row(type);
  let keys = [];
  if (['count', 'badge', 'channel', 'radar', 'spectrum'].includes(type)) keys = [...docCommon, ...scanKeys(type)];
  else if (type === 'map') keys = keysIn(sentenceAfter(between('### The map block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'chart') keys = keysIn(sentenceAfter(between('### The chart block', '\n```'), /It takes (.*?) only/s));
  else if (type === 'touchpad') keys = keysIn(sentenceAfter(between('**The touchpad block.**', '\n```'), /It takes (.*?) only/s));
  else {
    keys = [...docCommon, ...keysIn(r.keys.replace(/\+ text keys/, '')), ...(r.text ? docText : [])];
    if (type === 'value') keys.push(...keysIn(between('- `value`:', '- `button`:')).filter((k) => k === 'clip'));   // the bullet adds clip
    if (type === 'button') keys.push(...keysIn(between('- `button`:', 'Colours:')).filter((k) => ['edge', 'disabled', 'icon', 'pressed', 'selected'].includes(k)));
    if (type === 'para') keys.push(...keysIn(between('Keys: `line_h`', 'A para\'s `fit`').replace(/^/, '`line_h`')));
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

// Where the doc and the loader disagree, the loader wins; the table follows it and the gap is pinned here, so the
// day the doc is fixed (or the loader changes) this test says so. See private/agent/notes/b2b/task2.md.
const DOC_ONLY = { para: ['on_tap', 'on_hold', 'text_y', 'underline', 'valign'] };   // doc: "+ text keys" and every block takes the common keys; loader (kAllowed): a para takes neither

for (const type of TYPES) {
  test(`doc check: ${type} keys equal the table's (both directions)`, () => {
    const doc = docKeys(type), table = names(list(type));
    const expectedDocOnly = DOC_ONLY[type] || [];
    assert.deepEqual(doc.filter((k) => !table.includes(k)), [...expectedDocOnly].sort(), `${type}: named in the doc, missing from the table`);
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
const baseFiles = () => {
  const m = new Map(Object.entries(walk(BASE)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
  const put = (p, b) => m.set(p, { bytes: new Uint8Array(b), size: b.length });
  const th = JSON.parse(dec.decode(m.get('theme.json').bytes));
  th.art = ['a.art']; th.fonts = ['f.fnt'];
  put('theme.json', Buffer.from(JSON.stringify(th)));
  put('art/a.art', makeArt(60, 50)); put('fonts/f.fnt', makeFont());
  return m;
};
// Where each type's block is added (the screen whose engine takes it) and the rect and keys it needs.
const HOST = { list: 'codex', para: 'omens', map: 'domain', chart: 'detail', touchpad: 'aspect' };
const WHEN = { menu: 'labels.brand', scan: 'labels.brand', codex: 'labels.brand', omens: 'omens.detail', domain: 'domain.empty', detail: 'detail.page0', aspect: 'aspect.pad' };
const SAMPLE = { 'list.on_tap': 'open' };   // a list's tap must be open (or select on Files)
const SCAN = ['count', 'badge', 'channel', 'radar', 'spectrum'];
const ONE = ['radar', 'list', 'para', 'map', 'chart', 'touchpad'];
const BASEBLOCK = {
  text: { rect: [0, 60, 100, 50], text: 'X' }, value: { rect: [0, 60, 100, 50], source: 'mesh.nodes' },
  picture: { rect: [0, 60, 60, 50], art: 'a.art' }, button: { rect: [0, 60, 100, 50], on_tap: 'mark_poi' }, group: { rect: [0, 60, 100, 50] },
  count: { rect: [0, 60, 100, 60], source: 'wifi.count' }, badge: { rect: [0, 60, 62, 62] }, channel: { rect: [0, 60, 100, 44] },
  radar: { rect: [0, 60, 100, 100] }, spectrum: { rect: [0, 60, 100, 44] },
  list: { rect: [8, 52, 300, 200], source: 'codex.filtered', row_h: 44 }, para: { rect: [8, 60, 300, 100], source: 'omens.detail', line_h: 12, lines: 8 },
  map: { rect: [8, 52, 224, 168] }, chart: { rect: [8, 52, 300, 40] }, touchpad: { rect: [88, 84, 304, 128] },
};
// Load the demo theme with one block of `type` carrying `extra`; the loader's problems naming that block (or an unknown key).
function trial(type, extra) {
  const files = baseFiles();
  const sid = HOST[type] || (SCAN.includes(type) ? 'scan' : 'menu'), p = `screens/${sid}.json`;
  const f = JSON.parse(dec.decode(files.get(p).bytes));
  if (ONE.includes(type)) f.blocks = f.blocks.filter((b) => b.type !== type);   // one per screen: swap the demo's own
  const item = f.blocks.length;
  f.blocks.push({ type, ...BASEBLOCK[type], ...extra });
  const b = enc.encode(JSON.stringify(f));
  files.set(p, { bytes: b, size: b.length });
  const r = v2.load(files);
  return { ok: r.ok, mine: r.problems.filter((q) => q.file === p && q.item === item), all: r.problems, why: r.why };
}

for (const type of TYPES) {
  test(`loader check: ${type} takes each table key (${PROPS[type].map((p) => p.key).join(' ')})`, () => {
    for (const p of PROPS[type]) {
      const r = trial(type, { [p.key]: p.key === 'when' ? WHEN[HOST[type] || (SCAN.includes(type) ? 'scan' : 'menu')] : `${type}.${p.key}` in SAMPLE ? SAMPLE[`${type}.${p.key}`] : p.sample });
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
