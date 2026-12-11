// The 2.0 how-to page (designer/v2/help.html) and the editor's Help link.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { read, ROOT } from './_util.mjs';

const HELP = 'web/designer/v2/help.html';
const GALLERY = 'https://em3ritus.github.io/umbravox-community-themes/';
const FORMAT = 'https://github.com/Em3ritus/umbravox/blob/main/docs/v2/format.md';

test('help.html exists with a 2.0 title', () => {
  assert.ok(fs.existsSync(path.join(ROOT, HELP)));
  assert.match(read(HELP), /<title>[^<]*2\.0[^<]*<\/title>/);
});

test('the five steps are h2 sections, in order', () => {
  const h2 = [...read(HELP).matchAll(/<h2[^>]*>([\s\S]*?)<\/h2>/g)].map(m => m[1].toLowerCase());
  const want = ['open the editor', 'pick a starting point', 'design it', 'put it on your device', 'share it'];
  let at = -1;
  for (const w of want) {
    const i = h2.findIndex((t, k) => k > at && t.includes(w));
    assert.ok(i > at, `h2 "${w}" after the previous step (h2s: ${h2.join(' | ')})`);
    at = i;
  }
});

test('the page uses the editor\'s own words and the device path', () => {
  const t = read(HELP);
  for (const s of ['MENU &gt; THEMES', '/themes/', 'Install over USB', 'Download zip', 'Share', '3 seconds', 'Chrome or Edge'])
    assert.ok(t.includes(s), s);
});

test('links resolve from designer/v2/', () => {
  const t = read(HELP);
  assert.match(t, /href="\.\/v2\.css"/);
  assert.match(t, /href="\.\/"/);
  assert.match(t, /href="\.\.\/"/);
  assert.ok(t.includes(`href="${FORMAT}"`), 'format docs');
  assert.ok(t.includes(`href="${GALLERY}"`), 'gallery');
});

test('a v1 vs 2.0 note mentions the CYD', () => {
  assert.match(read(HELP), /<h2[^>]*>[^<]*v1[^<]*<\/h2>[\s\S]*?CYD/);
});

test('the editor links Help and the assembler copies v2/', () => {
  assert.match(read('web/designer/v2/index.html'), /<a class="step" href="\.\/help\.html">Help<\/a>/);
  assert.ok(read('tools/assemble-designer.sh').includes('cp -r "$SRC/v2/." "$OUT/v2/"'));
});
