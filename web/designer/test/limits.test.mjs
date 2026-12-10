import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { ROOT, read } from './_util.mjs';

const limits = JSON.parse(fs.readFileSync(path.join(ROOT, 'web/designer/js/limits.json'), 'utf8'));
const header = read('ui/themepack.h');
const cpp = read('ui/themepack.cpp');
const NUMERIC = ['MAX_PACKS', 'MAX_NAME', 'MAX_HEADER', 'MAX_AUTHOR', 'MAX_JSON', 'MAX_EMBLEM', 'MAX_PACK',
  'MAX_EMBLEM_DIM', 'MAX_EMBLEM_COLORS'];

test('numeric limits equal the constexprs in ui/themepack.h', () => {
  for (const k of NUMERIC) {
    const m = new RegExp('constexpr\\s+\\w+\\s+' + k + '\\s*=\\s*(\\d+)\\s*;').exec(header);
    assert.ok(m, 'constant ' + k + ' not found in ui/themepack.h');
    assert.equal(limits[k], Number(m[1]), k);
  }
  assert.equal(limits.MAX_FOLDERS_EXAMINED, Number(/constexpr\s+int\s+BAD_MAX\s*=\s*(\d+)/.exec(header)[1]));
  assert.equal(limits.MAX_LAYOUT_JSON, Number(/constexpr\s+size_t\s+MAX_JSON\s*=\s*(\d+)/.exec(read('ui/themelayout.h'))[1]), 'MAX_LAYOUT_JSON');
  assert.equal(limits.MIN_EDGE_CONTRAST_X10, Number(/MIN_EDGE_CONTRAST_X10\s*=\s*(\d+)/.exec(read('ui/contrast.h'))[1]));
});

test('the font and picture limits equal ui/fontpack.h, ui/artpack.h, ui/packassets.h and ui/layout_engine.h', () => {
  const num = (file, k) => Number(new RegExp('\\b' + k + '\\s*=\\s*(\\d+)').exec(read(file))[1]);
  assert.equal(limits.MAX_FONT, num('ui/fontpack.h', 'MAX_FONT'));
  assert.equal(limits.MAX_ART, num('ui/artpack.h', 'MAX_ART'));
  assert.equal(limits.MAX_ART_TOTAL, num('ui/artpack.h', 'MAX_ART_TOTAL'));
  assert.equal(limits.MAX_ART_FRAMES, num('ui/artpack.h', 'MAX_ART_FRAMES'));
  assert.equal(limits.MAX_FONTS, num('ui/packassets.h', 'MAX_FONTS'));
  assert.equal(limits.MAX_ARTS, num('ui/packassets.h', 'MAX_ARTS'));
  assert.equal(limits.MAX_DECOR, num('ui/layout_engine.h', 'MAX_DECOR'));
});

test('the radar clip limits equal ui/themepack.h (MAX_CLIP is built from three constants)', () => {
  const n = (k) => Number(new RegExp('constexpr\\s+(?:int|size_t)\\s+(?:\\w+\\s*=\\s*\\d+\\s*,\\s*)*' + k + '\\s*=\\s*(\\d+)').exec(header)[1]);
  const hdr = n('CLIP_HDR'), frames = n('MAX_CLIP_FRAMES'), w = n('CLIP_W'), h = n('CLIP_H');
  assert.equal(limits.MAX_CLIP, hdr + frames * Math.floor((w * h + 1) / 2));
  assert.equal(limits.MAX_CLIPS, Number(/constexpr\s+int\s+MAX_CLIPS\s*=\s*(\d+)/.exec(header)[1]));
});

test('reserved names equal the list in admit()', () => {
  const m = /reserved\[\]\s*=\s*\{([^}]*)\}/.exec(cpp);
  assert.ok(m, 'reserved[] not found in ui/themepack.cpp');
  const names = [...m[1].matchAll(/"([^"]*)"/g)].map((x) => x[1]);
  assert.ok(names.length > 0);
  assert.deepEqual([...limits.reservedNames].sort(), [...names].sort());
});

test('folder rule matches folderNameOk', () => {
  const re = new RegExp(limits.folderName.pattern);
  for (const ok of ['a', 'A_b-9', 'x'.repeat(31)]) assert.ok(re.test(ok), ok);
  for (const bad of ['', '.', '..', 'a b', 'x'.repeat(32), 'a/b', 'é']) assert.ok(!re.test(bad), bad);
});

test('limitation texts: 20 entries, each with id, text and where', () => {
  const entries = Object.entries(limits.limitations);
  assert.equal(entries.length, 20);
  for (const [k, v] of entries) {
    assert.equal(v.id, k);
    assert.ok(typeof v.text === 'string' && v.text.length > 20 && v.text.length < 400, k);
    assert.ok(Array.isArray(v.where) && v.where.length > 0, k);
    for (const w of v.where) assert.ok(['design', 'install', 'docs', 'device'].includes(w), k + ':' + w);
    assert.ok(v.where.includes('docs'), k + ' must be in the docs');
  }
  assert.match(limits.limitations.packs.text, /32 folders/);
  assert.match(limits.limitations.skipped.text, /N SKIPPED/);
  assert.match(limits.limitations.skipped.text, /DIAG LOG/);
  assert.match(limits.limitations.characters.text, /quote/);
  for (const id of ['usbbrowser', 'usbreset', 'usbreboot', 'usbexclusive']) assert.deepEqual(limits.limitations[id].where, ['install', 'docs'], id);
  assert.match(limits.limitations.usbbrowser.text, /Chrome or Edge/);
  assert.match(limits.limitations.usbreset.text, /reset/);
  assert.match(limits.limitations.usbreboot.text, /next boot/);
  assert.match(limits.limitations.usbexclusive.text, /serial monitor/);
});

test('every limitation is in docs/theme-packs.md, and the heading counts them', () => {
  const doc = read('docs/theme-packs.md');
  const m = /^## The (\d+) limitations$/m.exec(doc);
  assert.ok(m, 'heading');
  const items = doc.slice(m.index).split(/\n## /)[0].match(/^\d+\. \*\*/gm) || [];
  assert.equal(items.length, Number(m[1]), 'the heading number equals the numbered items');
  for (const k of ['usbbrowser', 'usbreset', 'usbreboot', 'usbexclusive']) {
    const words = limits.limitations[k].text.split('.')[0];
    assert.ok(doc.replace(/\s+/g, ' ').includes(words), k + ': "' + words + '" missing from the docs');
  }
});

const KB = (n) => (n / 1024 === Math.floor(n / 1024) ? [n / 1024 + ' KB'] : [(n / 1024).toFixed(1) + ' KB']);
test('every numeric limit appears in docs/theme-packs.md', () => {
    const doc = read('docs/theme-packs.md');
    for (const k of [...NUMERIC, 'MAX_FOLDERS_EXAMINED']) {
      const n = limits[k];
      const forms = [String(n), n.toLocaleString('en-US'), ...(n >= 1024 ? KB(n) : [])];
      assert.ok(forms.some((f) => doc.includes(f)), k + ' (' + forms.join(' / ') + ') missing from the docs');
    }
  });

test('MAX_VIDEO_TOTAL equals v2lim::MAX_VIDEO_TOTAL in ui/v2/limits.h (one source for the designer and tools/sdput.py)', () => {
  const m = /constexpr\s+unsigned\s+MAX_VIDEO_TOTAL\s*=\s*(\d+)\s*;/.exec(read('ui/v2/limits.h'));
  assert.ok(m, 'MAX_VIDEO_TOTAL not found in ui/v2/limits.h');
  assert.equal(limits.MAX_VIDEO_TOTAL, Number(m[1]));
  const sd = /^MAX_VIDEO_TOTAL\s*=\s*(\d+)/m.exec(read('tools/sdput.py'));
  assert.ok(sd, 'MAX_VIDEO_TOTAL not found in tools/sdput.py');
  assert.equal(Number(sd[1]), limits.MAX_VIDEO_TOTAL, 'tools/sdput.py');
});
