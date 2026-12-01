// Designer 2.0 stage (b2a), task 3: the drag arithmetic of the canvas editor (pure; the loader still judges the result).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { dragRect, clientToLogical, nudge } from '../v2/js/snap.js';

test('a move snaps an edge to a neighbour\'s edge within 4 px and reports the guide', () => {
  const r = dragRect([160, 49, 30, 20], 'move', -8, 0, [[100, 0, 50, 20]]);      // left edge lands at 152, a neighbour's right edge is 150
  assert.equal(r.rect[0], 150);
  assert.deepEqual(r.guides.x, [150]);
  assert.equal(r.rect[1], 48);                                                  // y: 50 on the 4 px grid
});

test('a move with no neighbour near lands on the 4 px grid', () => {
  const r = dragRect([10, 10, 20, 20], 'move', 5, 3, []);
  assert.deepEqual(r.rect, [16, 12, 20, 20]);
  assert.deepEqual(r.guides, { x: [], y: [] });
});

test('a move snaps its centre to a neighbour\'s centre', () => {
  const r = dragRect([200, 100, 40, 20], 'move', 1, 0, [[100, 0, 140, 20]]);     // centre 221 vs neighbour centre 170 is far; right edge 241 vs 240 near
  assert.equal(r.rect[0] + r.rect[2], 240);
  const c = dragRect([60, 100, 40, 20], 'move', 1, 0, [[0, 0, 160, 20]]);        // centre 81 vs neighbour centre 80
  assert.equal(c.rect[0] + c.rect[2] / 2, 80);
  assert.deepEqual(c.guides.x, [80]);
});

test('a resize past the opposite edge clamps the size to 4', () => {
  assert.deepEqual(dragRect([40, 40, 20, 20], 'se', -50, -50, []).rect, [40, 40, 4, 4]);
  assert.deepEqual(dragRect([40, 40, 20, 20], 'nw', 50, 50, []).rect, [56, 56, 4, 4]);
});

test('a resize moves only the dragged edge', () => {
  assert.deepEqual(dragRect([40, 40, 20, 20], 'e', 8, 9, []).rect, [40, 40, 28, 20]);
  assert.deepEqual(dragRect([40, 40, 20, 20], 's', 9, 8, []).rect, [40, 40, 20, 28]);
});

test('client pixels become logical 480x320 pixels', () => {
  assert.deepEqual(clientToLogical(480, 160, { left: 0, top: 0, width: 960, height: 640 }), [240, 80]);
  assert.deepEqual(clientToLogical(110, 70, { left: 10, top: 30, width: 480, height: 320 }), [100, 40]);
});

test('nudge moves by whole pixels', () => {
  assert.deepEqual(nudge([8, 8, 10, 10], 1, 0), [9, 8, 10, 10]);
  assert.deepEqual(nudge([8, 8, 10, 10], 0, -4), [8, 4, 10, 10]);
});
