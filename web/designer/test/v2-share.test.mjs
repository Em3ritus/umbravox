// Designer 2.0: the Share button's gate and warning.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { v2ShareState } from '../v2/js/canvas.js';

test('Share is off while the download gate is closed', () => {
  const s = v2ShareState({ ok: false, why: 'x' }, 'MINE', '');
  assert.equal(s.enabled, false);
  assert.equal(s.warn, '');
});
test('Share is on when the gate is open and the name is free', () => {
  assert.deepEqual(v2ShareState({ ok: true, why: '' }, 'MINE', ''), { enabled: true, warn: '' });
  assert.deepEqual(v2ShareState({ ok: true, why: '' }, 'MINE', 'OTHER'), { enabled: true, warn: '' });
});
test('the gallery name warns but leaves Share enabled', () => {
  const s = v2ShareState({ ok: true, why: '' }, 'cosmic two ', 'COSMIC TWO');
  assert.equal(s.enabled, true);
  assert.match(s.warn, /Change the name before sharing/);
});
