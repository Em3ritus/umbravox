// Designer 2.0 (b2b) task 3: the pure helpers behind the property panel (value parsing, display, field list).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseField, formatValue, fieldsFor, itemOf, listed } from '../v2/js/panel.js';
import { PROPS } from '../v2/js/props.js';

const ent = (type, key) => PROPS[type].find((x) => x.key === key);

test('blank means remove the key, for every kind', () => {
  for (const k of ['int', 'colour', 'text', 'enum', 'art', 'font', 'source', 'json'])
    for (const s of ['', '   ']) assert.deepEqual(parseField({ key: 'x', kind: k, values: ['a'] }, s), { value: undefined }, k);
});

test('int: whole numbers inside min and max', () => {
  const sc = ent('text', 'scale');
  assert.deepEqual(parseField(sc, ' 3 '), { value: 3 });
  assert.deepEqual(parseField(sc, '1'), { value: 1 });
  for (const bad of ['0', '5', '2.5', 'two', '1e1', '--1', '0x2']) assert.ok(parseField(sc, bad).error, bad);
  assert.match(parseField(sc, '9').error, /1.*4/);
  assert.deepEqual(parseField({ key: 'n', kind: 'int' }, '-7'), { value: -7 });
});

test('enum: only a listed value', () => {
  const al = ent('text', 'align');
  assert.deepEqual(parseField(al, ' left '), { value: 'left' });
  assert.ok(parseField(al, 'middle').error);
  assert.match(parseField(al, 'x').error, /left, center, right/);
});

test('json: parsed, or the parser reason', () => {
  const fr = ent('text', 'frame');
  assert.deepEqual(parseField(fr, '{"art":"a.art","slice":[1,2,3,4]}'), { value: { art: 'a.art', slice: [1, 2, 3, 4] } });
  assert.deepEqual(parseField(ent('para', 'fit'), 'true'), { value: true });
  assert.deepEqual(parseField(ent('para', 'fit'), 'false'), { value: false });
  assert.ok(parseField(fr, '{nope').error);
});

test('colour, text, art, font, source: trimmed strings (text keeps its spaces)', () => {
  assert.deepEqual(parseField(ent('text', 'bg'), '  #aabbcc '), { value: '#aabbcc' });
  assert.deepEqual(parseField(ent('text', 'text'), ' HI there '), { value: ' HI there ' });
  assert.deepEqual(parseField(ent('picture', 'art'), 'a.art'), { value: 'a.art' });
  assert.deepEqual(parseField(ent('text', 'font'), ' f.fnt'), { value: 'f.fnt' });
  assert.deepEqual(parseField(ent('value', 'source'), 'mesh.nodes '), { value: 'mesh.nodes' });
});

test('formatValue shows what parseField takes back', () => {
  assert.equal(formatValue(ent('text', 'scale'), undefined), '');
  assert.equal(formatValue(ent('text', 'scale'), 2), '2');
  assert.equal(formatValue(ent('text', 'text'), 'HI'), 'HI');
  assert.equal(formatValue(ent('para', 'fit'), true), 'true');
  assert.equal(formatValue(ent('text', 'frame'), { art: 'a', slice: [1, 1, 1, 1] }), '{"art":"a","slice":[1,1,1,1]}');
  for (const [t, k, v] of [['text', 'scale', 2], ['text', 'underline', { y: 3 }], ['para', 'fit', false], ['text', 'text', 'x y']])
    assert.deepEqual(parseField(ent(t, k), formatValue(ent(t, k), v)), { value: v });
  assert.equal(formatValue(ent('text', 'text'), 12), '12');       // a wrong-typed value in the file is shown, not hidden
});

test('fieldsFor: the type\'s entries in table order with current values; type and rect never; group blocks left out', () => {
  const f = fieldsFor('text', { type: 'text', rect: [0, 0, 9, 9], text: 'HI', scale: 2 });
  assert.deepEqual(f.map((x) => x.key), PROPS.text.map((x) => x.key));
  const byKey = Object.fromEntries(f.map((x) => [x.key, x]));
  assert.equal(byKey.text.text, 'HI'); assert.equal(byKey.text.present, true);
  assert.equal(byKey.scale.text, '2');
  assert.equal(byKey.ink.text, ''); assert.equal(byKey.ink.present, false);
  assert.ok(byKey.scale.help.length > 0 && byKey.scale.min === 1);
  assert.ok(!fieldsFor('group', { type: 'group', blocks: [] }).some((x) => x.key === 'blocks'));
  assert.ok(!f.some((x) => x.key === 'type' || x.key === 'rect'));
  assert.deepEqual(fieldsFor('nonsense', {}), []);
  assert.deepEqual(fieldsFor('text', null).map((x) => x.key), PROPS.text.map((x) => x.key));
});

test('itemOf finds the block\'s own JSON, top level or inside a group', () => {
  const file = { blocks: [{ type: 'text' }, { type: 'group', blocks: [{ type: 'badge' }, { type: 'picture' }] }, { include: 's' }] };
  assert.equal(itemOf(file, { item: 0, child: -1 }).type, 'text');
  assert.equal(itemOf(file, { item: 1, child: 1 }).type, 'picture');
  assert.equal(itemOf(file, { item: 1, child: -1 }).type, 'group');
  assert.equal(itemOf(file, { item: 2, child: -1 }).include, 's');
  assert.equal(itemOf(file, { item: 9, child: -1 }), null);
  assert.equal(itemOf(null, { item: 0, child: -1 }), null);
  assert.equal(itemOf(file, { item: 0, child: 0 }), null);
});

test('listed: the theme\'s art and font names, strings only', () => {
  assert.deepEqual(listed({ art: ['a.art', 3, 'b.art'], fonts: ['f.fnt'] }, 'art'), ['a.art', 'b.art']);
  assert.deepEqual(listed({ fonts: ['f.fnt'] }, 'art'), []);
  assert.deepEqual(listed(null, 'fonts'), []);
  assert.deepEqual(listed({ art: 'x' }, 'art'), []);
});

test('text fields keep leading and trailing spaces; blank-only still removes the key', () => {
  assert.deepEqual(parseField({ key: 'template', kind: 'text' }, ' {} '), { value: ' {} ' });
  assert.deepEqual(parseField({ key: 'template', kind: 'text' }, '   '), { value: undefined });
  assert.deepEqual(parseField({ key: 'ink', kind: 'colour' }, ' red '), { value: 'red' });
});
