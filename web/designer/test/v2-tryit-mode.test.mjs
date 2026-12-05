// Designer 2.0 stage (d), task 3: the Try it driver with a fake tryit, a fake clock and a fake document.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createTryIt } from '../v2/js/tryit.js';

function rig(answers = []) {
  const calls = [], states = [], drawn = [];
  let t = 1000, queue = [], nextId = 1, cancelled = [], hidden = false;
  let alertUp = false;   // the driver's alert in the sample scene (a tap on it takes it down: dismiss())
  const listeners = new Map();
  const tryit = {
    begin: (p) => { calls.push(['begin', p]); return true; },
    step: (now, down, x, y) => { calls.push(['step', now, down ? 1 : 0, x, y]); return answers.length ? answers.shift() : 'none'; },
    frame: () => new Uint16Array(4), screen: () => 2, ring: () => false, canBack: () => true,
    note: () => 'turn logging on or off',
    alert: (level, now) => { alertUp = level >= 0; return calls.push(['alert', level, now]); },
    alertOn: () => alertUp,
    back: () => calls.push(['back']), restart: () => calls.push(['restart']), end: () => calls.push(['end']),
  };
  const doc = {
    get visibilityState() { return hidden ? 'hidden' : 'visible'; },
    addEventListener: (n, f) => listeners.set(n, f), removeEventListener: (n) => listeners.delete(n),
  };
  const raf = (cb) => { const id = nextId++; queue.push([id, cb]); return id; };
  const caf = (id) => { cancelled.push(id); queue = queue.filter(([i]) => i !== id); };
  const tick = () => { t += 16; const q = queue; queue = []; for (const [, cb] of q) cb(t); };
  const ti = createTryIt({ tryit, draw: (f) => drawn.push(f), onState: (s) => states.push(s), raf, caf, now: () => t, doc });
  return { ti, calls, states, drawn, tick, cancelled, listeners, hide: () => { hidden = true; listeners.get('visibilitychange')(); }, dismiss: () => { alertUp = false; } };
}
const steps = (r) => r.calls.filter((c) => c[0] === 'step');

test('loop_feeds_pointer', () => {
  const r = rig();
  assert.equal(r.ti.start(3), true);
  assert.deepEqual(r.calls[0], ['begin', 3]);
  r.ti.pointer('down', 10, 10); r.tick(); r.tick();
  r.ti.pointer('up', 10, 10); r.tick();
  const s = steps(r);
  assert.equal(s.length, 3);
  assert.deepEqual(s.map((c) => c[2]), [1, 1, 0]);
  assert.ok(s[0][1] < s[1][1] && s[1][1] < s[2][1]);
  assert.deepEqual([s[0][3], s[0][4]], [10, 10]);
  assert.equal(r.drawn.length, 4);                 // one on start, one per tick
});

test('device_note_shown', () => {
  const r = rig(['device', 'moved']);
  r.ti.start(0); r.tick();
  assert.equal(r.states.at(-1).note, 'turn logging on or off');
  r.tick();
  assert.equal(r.states.at(-1).note, '');
});

test('stops_on_edit_and_hidden', () => {
  const r = rig();
  r.ti.start(0); r.tick();
  r.hide();
  assert.equal(r.ti.running(), false);
  assert.equal(r.cancelled.length, 1);
  assert.ok(r.calls.some((c) => c[0] === 'end'));
  assert.equal(r.states.at(-1).running, false);
  assert.equal(r.listeners.size, 0);
  r.ti.start(1);
  assert.equal(r.calls.filter((c) => c[0] === 'begin').length, 2);
  assert.equal(r.ti.running(), true);
});

test('no_step_after_stop', () => {
  const r = rig();
  r.ti.start(0); r.tick(); r.ti.stop();
  const n = steps(r).length;
  r.tick(); r.tick(); r.ti.pointer('down', 1, 1); r.tick();
  assert.equal(steps(r).length, n);
  r.ti.stop();                                        // stopping twice is harmless
  assert.equal(r.calls.filter((c) => c[0] === 'end').length, 1);
});

test('back_restart_and_state', () => {
  const r = rig(['device']);
  r.ti.start(0); r.tick();
  assert.equal(r.states.at(-1).canBack, true);
  assert.equal(r.states.at(-1).screenId, 2);
  r.ti.back(); assert.ok(r.calls.some((c) => c[0] === 'back'));
  assert.equal(r.states.at(-1).note, '');
  r.ti.restart(); assert.ok(r.calls.some((c) => c[0] === 'restart'));
});

test('refused_begin_does_not_run', () => {
  const r = rig(); r.ti.start = r.ti.start;
  const ti = createTryIt({ tryit: { begin: () => false, end() {} }, draw() {}, onState() {}, raf: () => 1, caf() {}, now: () => 0, doc: { addEventListener() {}, removeEventListener() {} } });
  assert.equal(ti.start(0), false); assert.equal(ti.running(), false);
});

// ------------------------------------------------------------- final review fixes
test('tap_between_two_frames_is_kept', () => {
  const r = rig();
  r.ti.start(0); r.tick();
  r.ti.pointer('down', 40, 50); r.ti.pointer('up', 40, 50);   // both inside one animation frame
  r.tick(); r.tick();
  const s = steps(r).slice(1);
  assert.deepEqual(s.map((c) => c[2]), [1, 0, 0], 'the device sees the down edge, then the up');
  assert.deepEqual([s[0][3], s[0][4]], [40, 50]);
  assert.ok(s[0][1] < s[1][1], 'the clock moves between the two steps');
});

test('cancel_drops_the_latched_tap_but_release_keeps_it', () => {
  const r = rig();
  r.ti.start(0);
  r.ti.pointer('down', 5, 5); r.ti.pointer('cancel', 5, 5); r.tick();
  assert.deepEqual(steps(r).map((c) => c[2]), [0], 'a cancelled touch is not a tap');
  r.ti.pointer('down', 5, 5); r.ti.pointer('up', 5, 5); r.ti.pointer('release'); r.tick();   // lostpointercapture follows pointerup
  assert.deepEqual(steps(r).map((c) => c[2]), [0, 1, 0]);
});

test('release_ends_a_hold', () => {
  const r = rig();
  r.ti.start(0);
  r.ti.pointer('down', 9, 9); r.tick();
  r.ti.pointer('release'); r.tick();                             // window blur / lost capture mid-hold
  assert.deepEqual(steps(r).map((c) => c[2]), [1, 0]);
});

test('coordinates_are_clamped_to_the_panel', () => {
  const r = rig();
  r.ti.start(0);
  r.ti.pointer('down', -7, 900); r.tick();
  r.ti.pointer('move', 5000, -1); r.tick();
  const s = steps(r);
  assert.deepEqual([s[0][3], s[0][4]], [0, 319]);
  assert.deepEqual([s[1][3], s[1][4]], [479, 0]);
});

test('idle_frames_are_not_redrawn_every_tick', () => {
  const r = rig();
  r.ti.start(0);
  const base = r.drawn.length;
  for (let i = 0; i < 12; i++) r.tick();                         // 12 x 16 ms with nothing happening
  assert.ok(r.drawn.length - base <= 3, `drew ${r.drawn.length - base} of 12`);
  assert.ok(r.drawn.length - base >= 1, 'the radar still moves');
});

test('changes_are_drawn_at_once', () => {
  const r = rig(['none', 'moved', 'none', 'device']);
  r.ti.start(0);
  const base = r.drawn.length;
  r.tick(); r.tick(); r.tick(); r.tick();
  assert.ok(r.drawn.length - base >= 2, 'moved and device results draw on their tick');
});

// ---- alerts-v2, task 7: the fire-alert control ----
test('fire_alert_reaches_the_driver_and_the_state', () => {
  const r = rig(), rr = rig();
  rr.ti.start(0);
  assert.equal(rr.ti.alert('high'), true, 'a running try takes it');
  assert.equal(rr.states.at(-1).alert, 'high');
  rr.ti.alert('off');
  assert.equal(rr.states.at(-1).alert, 'off');
  assert.equal(r.ti.alert('low'), false, 'nothing runs: nothing to fire');
});
test('fire_alert_levels_and_restart', () => {
  const r = rig();
  r.ti.start(0);
  for (const [name, n] of [['low', 0], ['med', 1], ['high', 2], ['off', -1]]) {
    r.ti.alert(name);
    assert.deepEqual(r.calls.filter((c) => c[0] === 'alert').at(-1), ['alert', n, r.calls.filter((c) => c[0] === 'alert').at(-1)[2]], name);
  }
  r.ti.alert('med'); r.ti.restart();
  assert.equal(r.states.at(-1).alert, 'off', 'a restart puts the sample scene back');
  assert.equal(r.ti.alert('nonsense'), false);
});
test('tap_dismissed_alert_turns_the_control_off', () => {
  const r = rig(['none', 'none']);
  r.ti.start(0);
  r.ti.alert('high'); r.tick();
  assert.equal(r.states.at(-1).alert, 'high', 'still up before the tap');
  r.ti.pointer('down', 240, 160); r.dismiss(); r.tick();   // the driver took the alert down on that tap
  assert.equal(r.states.at(-1).alert, 'off', 'the fire-alert control follows the dismissed alert');
  assert.equal(r.states.at(-1).note, '', 'no board-only note');
});
