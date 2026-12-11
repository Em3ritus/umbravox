// Designer 2.0 (b2b) task 4: autosave. A debounced write of the theme's files to a store (IndexedDB in the page, memory here).
import { test, mock } from 'node:test';
import assert from 'node:assert/strict';
import { createAutosave, memoryStore } from '../v2/js/autosave.js';

const files = (n) => new Map([['theme.json', { bytes: new Uint8Array([1, 2, n]), size: 3 }], ['art/a.art', { bytes: new Uint8Array([9, n]), size: 2 }]]);

test('schedule is debounced: several calls inside the delay make one write of the last files', async () => {
  mock.timers.enable({ apis: ['setTimeout', 'Date'] });
  try {
    const store = memoryStore(); let writes = 0; const set = store.set; store.set = async (...a) => { writes++; return set(...a); };
    const a = createAutosave(store, { delay: 1000, now: () => 5 });
    a.schedule(files(1)); mock.timers.tick(600); a.schedule(files(2)); mock.timers.tick(600);
    assert.equal(writes, 0);
    mock.timers.tick(400);
    await a.flushed();
    assert.equal(writes, 1);
    const r = await a.restore();
    assert.deepEqual([...r.files.get('theme.json').bytes], [1, 2, 2]);
    assert.equal(r.savedAt, 5);
  } finally { mock.timers.reset(); }
});

test('restore returns the saved bytes (a copy of what was scheduled); nothing saved gives null; clear empties and cancels a pending write', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const a = createAutosave(memoryStore(), { delay: 10 });
    assert.equal(await a.restore(), null);
    const f = files(3); a.schedule(f); f.get('theme.json').bytes[2] = 99;   // the bytes are copied when scheduled
    mock.timers.tick(10); await a.flushed();
    const r = await a.restore();
    assert.deepEqual([...r.files.keys()], ['theme.json', 'art/a.art']);
    assert.deepEqual([...r.files.get('theme.json').bytes], [1, 2, 3]);
    assert.deepEqual([...r.files.get('art/a.art').bytes], [9, 3]);
    assert.equal(r.files.get('art/a.art').size, 2);
    await a.clear();
    assert.equal(await a.restore(), null);
    a.schedule(files(4)); await a.clear(); mock.timers.tick(100); await a.flushed();
    assert.equal(await a.restore(), null);
  } finally { mock.timers.reset(); }
});

test('a store that fails does not throw out of schedule', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const a = createAutosave({ get: async () => null, set: async () => { throw new Error('quota'); }, del: async () => {} }, { delay: 1 });
    a.schedule(files(1)); mock.timers.tick(1);
    await a.flushed();
    assert.match(a.lastError || '', /quota/);
  } finally { mock.timers.reset(); }
});

test('flushNow writes a waiting save at once (the tab is closing) and does nothing when none waits', async () => {
  mock.timers.enable({ apis: ['setTimeout', 'Date'] });
  try {
    const store = memoryStore(); let writes = 0; const set = store.set; store.set = async (...a) => { writes++; return set(...a); };
    const a = createAutosave(store, { delay: 1000, now: () => 7 });
    a.flushNow(); await a.flushed();
    assert.equal(writes, 0);
    a.schedule(files(3)); mock.timers.tick(100);
    a.flushNow(); await a.flushed();
    assert.equal(writes, 1);
    assert.deepEqual([...(await a.restore()).files.get('art/a.art').bytes], [9, 3]);
    mock.timers.tick(2000); await a.flushed();
    assert.equal(writes, 1, 'the cancelled timer does not write again');
  } finally { mock.timers.reset(); }
});

// ---- fix round: finding 1, a second slot keeps the save a different theme is about to replace ----
const themed = (name, n) => { const b = new TextEncoder().encode(JSON.stringify({ name, author: 'a', screens: ['scan'] })); return new Map([['theme.json', { bytes: b, size: b.length }], ['x', { bytes: new Uint8Array([n]), size: 1 }]]); };
const settle = async (a) => { mock.timers.tick(1); await a.flushed(); };

test('a different theme moves the old save to the previous slot; the same theme does not', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const a = createAutosave(memoryStore(), { delay: 1, prev: memoryStore() });
    assert.equal(await a.previous(), null);
    a.schedule(themed('One', 1)); await settle(a);
    a.schedule(themed('One', 2)); await settle(a);
    assert.equal(await a.previous(), null, 'edits of the same theme keep no previous');
    a.schedule(themed('Two', 3)); await settle(a);
    const p = await a.previous();
    assert.equal(p.files.get('x').bytes[0], 2, 'the last save of One is kept');
    assert.equal((await a.restore()).files.get('x').bytes[0], 3);
    a.schedule(themed('Two', 4)); await settle(a);
    assert.equal((await a.previous()).files.get('x').bytes[0], 2, 'further edits of Two leave it alone');
    await a.clear();
    assert.equal(await a.previous(), null, 'start over forgets both');
  } finally { mock.timers.reset(); }
});

test('the previous slot is optional', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const a = createAutosave(memoryStore(), { delay: 1 });
    a.schedule(themed('One', 1)); await settle(a); a.schedule(themed('Two', 2)); await settle(a);
    assert.equal(await a.previous(), null);
    assert.equal(a.lastError, '');
  } finally { mock.timers.reset(); }
});

test('onWrite is called after each write settles, with lastError already set or cleared', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const seen = []; let fail = true;
    let a; a = createAutosave({ get: async () => null, set: async () => { if (fail) throw new Error('quota'); }, del: async () => {} }, { delay: 1, onWrite: () => seen.push(a.lastError) });
    a.schedule(files(1)); mock.timers.tick(1); await a.flushed();
    fail = false; a.schedule(files(2)); mock.timers.tick(1); await a.flushed();
    assert.deepEqual(seen, ['quota', '']);
  } finally { mock.timers.reset(); }
});

test('keepCurrent writes a save still waiting on the timer before copying it to Previous', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  try {
    const store = memoryStore(), prev = memoryStore();
    const a = createAutosave(store, { delay: 1000, prev });
    a.schedule(files(7));                       // waiting: the timer has not fired
    await a.keepCurrent();
    const p = await a.previous();
    assert.ok(p, 'Previous save holds the waiting write');
    assert.deepEqual([...p.files.get('theme.json').bytes], [1, 2, 7]);
  } finally { mock.timers.reset(); }
});
