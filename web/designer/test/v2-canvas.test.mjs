// Designer 2.0 stage (b2a), task 4: the parts of the canvas overlay that need no DOM.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { overlayModel, downloadGate } from '../v2/js/canvas.js';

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
