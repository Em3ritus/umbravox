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
