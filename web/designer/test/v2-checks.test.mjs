// Designer 2.0 stage (d), task 4: the checks table (pure; the page wiring is checked in a browser).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { checksTable, meterText } from '../v2/js/checks.js';

const screens = [{ id: 'scan', engine: 0 }, { id: 'menu', engine: -1 }, { id: 'info', engine: -1 }];
const green = { status: 'green', entry: 50, slow: 60, avg: 40, budgetEntry: 100, budgetSlow: 100, budgetAvg: 100 };
const ok = { ok: true, problems: [], more: false, screens };

test('header_ready', () => {
  const t = checksTable(ok, [green, green, green], [true, true, true]);
  assert.equal(t.ready, true);
  assert.equal(t.header, 'Ready to download and install');
  assert.equal(t.rows.length, 3);
  assert.equal(t.rows[0].status, 'green');
});

test('header_not_ready', () => {
  const r = { ...ok, ok: false, problems: [{ file: 'screens/info.json', reason: 'bad' }, { reason: 'theme wide' }] };
  const t = checksTable(r, [green, green, green], [true, true, true]);
  assert.equal(t.ready, false);
  assert.equal(t.header, '2 problems');
  assert.equal(t.rows[0].screen, -1);
  assert.equal(t.rows[0].id, 'Theme');
  assert.equal(t.rows[0].problems, 1);
  assert.equal(t.rows.find((x) => x.id === 'info').problems, 1);
  assert.equal(t.rows.find((x) => x.id === 'scan').problems, 0);
});

test('header_one_problem', () => {
  const t = checksTable({ ...ok, ok: false, problems: [{ reason: 'x' }] }, [green, green, green], [true, true, true]);
  assert.equal(t.header, '1 problem');
});

test('header_over_budget', () => {
  const red = { ...green, status: 'red', entry: 120 };
  const t = checksTable(ok, [green, red, green], [true, true, true]);
  assert.equal(t.ready, false);
  assert.equal(t.header, '1 screen over budget');
  assert.equal(checksTable(ok, [red, red, green], [true, true, true]).header, '2 screens over budget');
});

test('header_both', () => {
  const red = { ...green, status: 'red' };
  const r = { ...ok, ok: false, problems: [{ reason: 'a' }, { reason: 'b' }] };
  assert.equal(checksTable(r, [red, green, green], [true, true, true]).header, '2 problems, 1 screen over budget');
});

test('pct', () => {
  const t = checksTable(ok, [{ ...green, entry: 115, slow: 33.4 }, null, green], [true, true, true]);
  assert.equal(t.rows[0].entryPct, 115);
  assert.equal(t.rows[0].slowPct, 33);
  assert.equal(t.rows[1].status, '');
  assert.equal(t.rows[1].entryPct, null);
});

test('unreachable', () => {
  const t = checksTable(ok, [green, green, green], [true, false, true]);
  assert.equal(t.rows[1].reachable, false);
  assert.equal(t.rows[0].reachable, true);
  assert.equal(t.rows[0].kind, 'device screen');
  assert.equal(t.rows[1].kind, 'screen');
});

test('avgPct is the gated column; a slow frame over budget with a fine average is not red', () => {
  const m = { ...green, avg: 45, budgetAvg: 90, slow: 300, budgetSlow: 100 };   // status comes from the meter (green)
  const t = checksTable(ok, [m, null, green], [true, true, true]);
  assert.equal(t.rows[0].avgPct, 50);
  assert.equal(t.rows[0].slowPct, 300);
  assert.equal(t.rows[0].status, 'green');
  assert.equal(t.rows[1].avgPct, null);
  assert.match(t.header, /Ready/);
});

test('meter percentages read as estimates to the nearest 5 (the meter is within about 10 points of the board)', () => {
  assert.equal(meterText(null), '-');
  assert.equal(meterText(64), '~65%');
  assert.equal(meterText(112), '~110%');
  assert.equal(meterText(118), '~120%');
  assert.equal(meterText(0), '~0%');
});

// ---- alerts-v2, task 7: the alert figure and the built-in-look note ----
import { alertNote } from '../v2/js/checks.js';
test('alert_figure_per_scan_screen', () => {
  const al = { low: 90, med: 95, high: 60, worst: 95 };
  const t = checksTable(ok, [green, green, green], [true, true, true], [al, null, null]);
  assert.equal(t.rows[0].alertPct, 95);          // worst / budget average (100)
  assert.equal(t.rows[1].alertPct, null);
  assert.equal(checksTable(ok, [green, green, green], [true, true, true]).rows[0].alertPct, null);
});
test('alert_note_only_on_a_scan_screen_without_an_alert_block', () => {
  assert.equal(alertNote(true, false), 'Alerts use the built-in look on this screen: add an alert block to design them.');
  assert.equal(alertNote(true, true), '');
  assert.equal(alertNote(false, false), '');
});
