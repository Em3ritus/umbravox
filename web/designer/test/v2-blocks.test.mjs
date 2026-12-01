// Designer 2.0 stage (b2a), task 1: the uv2_* bridge lists every block of a screen (absolute rect, group, origin in its
// file), for accepted and for refused themes, so the canvas editor can lay boxes over the drawn screen.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { loadModule, walk } from './_v2wasm.mjs';

let M, v2;
before(async () => { M = await loadModule(); v2 = createV2(M); });

const BUILTIN = path.join(ROOT, 'ui/v2/builtin');
const DEMO = path.join(ROOT, 'docs/v2/examples/blocks-demo');
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const json = (e, p) => JSON.parse(new TextDecoder().decode(e.get(p).bytes));
const put = (e, p, o) => { const b = new TextEncoder().encode(JSON.stringify(o)); e.set(p, { bytes: b, size: b.length }); };

// How many Theme blocks a list of JSON items makes: a group is itself plus its children; an include is its set's blocks.
function count(items, e) {
  let n = 0;
  for (const it of items) {
    if (it.include) n += count(json(e, `sets/${it.include}.json`).blocks, e);
    else n += 1 + (it.blocks ? it.blocks.length : 0);
  }
  return n;
}

for (const [name, dir] of [['built-in', BUILTIN], ['blocks-demo', DEMO]]) {
  test(`${name}: every screen lists its blocks, each with an origin`, () => {
    const e = entries(dir);
    const r = v2.load(e);
    assert.equal(r.ok, true, r.why);
    r.screens.forEach((s, i) => {
      const file = json(e, `screens/${s.id}.json`);
      const bl = v2.blocks(i);
      assert.equal(bl.length, count(file.blocks, e), s.id);
      for (const b of bl) {
        assert.ok(b.item >= 0 && b.item < file.blocks.length, `${s.id} item ${b.item}`);
        assert.ok(b.w > 0 && b.h > 0, `${s.id} size`);
      }
    });
  });
}

test('a group child names its group and its index, and lies inside the group', () => {
  const e = entries(BUILTIN);
  const r = v2.load(e);
  let seen = 0;
  r.screens.forEach((s, i) => {
    const bl = v2.blocks(i), file = json(e, `screens/${s.id}.json`);
    bl.forEach((b) => {
      if (b.group < 0) return;
      seen++;
      const g = bl[b.group];
      // a child of an include is origin (include item, -1); a plain group's child is (item, its index in the group)
      if (file.blocks[b.item].include) assert.equal(b.child, -1, `${s.id}: include copy`);
      else assert.ok(b.child >= 0 && b.child < file.blocks[b.item].blocks.length, `${s.id}: child index`);
      assert.ok(b.x >= g.x && b.y >= g.y && b.x + b.w <= g.x + g.w && b.y + b.h <= g.y + g.h, `${s.id}: inside the group`);
    });
  });
  assert.ok(seen > 0, 'the built-in theme has group children');
});

test('a refused theme still lists its kept blocks with their original item index', () => {
  const e = entries(BUILTIN);
  const scan = json(e, 'screens/scan.json');
  scan.blocks.unshift({ type: 'text', rect: [0, 0, 10, 10], colour: 'ice' });   // an unknown key: this item is dropped
  put(e, 'screens/scan.json', scan);
  const r = v2.load(e);
  assert.equal(r.ok, false);
  assert.ok(r.drawable);
  const i = r.screens.findIndex((s) => s.id === 'scan');
  const bl = v2.blocks(i);
  assert.ok(bl.length > 0);
  assert.ok(bl.every((b) => b.item >= 1), 'item 0 was dropped, the others keep their file index');
});

test('blocks of an unknown screen is an empty list', () => {
  v2.load(entries(BUILTIN));
  assert.deepEqual(v2.blocks(99), []);
  assert.deepEqual(v2.blocks(-1), []);
});
