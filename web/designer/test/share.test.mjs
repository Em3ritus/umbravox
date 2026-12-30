// The Share button's link: the themes repository's submission form with its fields filled.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { shareUrl, THEMES_REPO, THEMES_SITE, FOLDER_RE, V2_PATH_RE } from '../js/share.js';

test('the share link opens the submission form with the fields filled', () => {
  const u = new URL(shareUrl({ name: 'MIDNIGHT EMBER', author: 'A & B' }, 'cosmic-two'));
  assert.equal(u.origin + u.pathname, 'https://github.com/' + THEMES_REPO + '/issues/new');
  assert.equal(u.searchParams.get('template'), 'submit-theme.yml');
  assert.equal(u.searchParams.get('title'), 'Theme: MIDNIGHT EMBER');
  assert.equal(u.searchParams.get('theme-name'), 'MIDNIGHT EMBER');
  assert.equal(u.searchParams.get('author'), 'A & B');
  assert.equal(u.searchParams.get('based-on'), 'cosmic-two');
});

test('no author and no based-on leave those fields out', () => {
  const u = new URL(shareUrl({ name: 'X', author: '' }));
  assert.equal(u.searchParams.has('author'), false);
  assert.equal(u.searchParams.has('based-on'), false);
});

test('a based-on that is not a folder name is dropped', () => {
  for (const bad of ['../x', 'a b', 'https://x/y']) assert.equal(new URL(shareUrl({ name: 'X' }, bad)).searchParams.has('based-on'), false);
});

test('the folder rule', () => {
  for (const ok of ['a', 'midnight-ember', 'A_1', 'x'.repeat(31)]) assert.ok(FOLDER_RE.test(ok), ok);
  for (const bad of ['', '..', 'a/b', 'a b', 'x'.repeat(32), 'a.b', 'a\n']) assert.equal(FOLDER_RE.test(bad), false, JSON.stringify(bad));
});

test('the themes site is an https folder address', () => {
  assert.match(THEMES_SITE, /^https:\/\/[a-z0-9.-]+\/[a-z0-9-]+\/$/);
});

test('the format-2 path rule', () => {
  for (const ok of ['theme.json', 'screens/scan.json', 'sets/a_1.json', 'art/x-y.art', 'fonts/f.fnt', 'video/v.vid']) assert.ok(V2_PATH_RE.test(ok), ok);
  for (const bad of ['screens/A.json', '../theme.json', 'screens/a/b.json', 'screens/scan.json\n', 'art/x.json']) assert.equal(V2_PATH_RE.test(bad), false, JSON.stringify(bad));
});

test('shareUrl palette: a built-in palette (0-10) adds the form option text; anything else adds nothing', () => {
  const names = ['UMBRAVOX', 'BAPH0MAU5', 'COSMIC MUFFIN', 'SLICK', 'EMBER', 'SKULD', 'GLACIER', 'OBSIDIAN', 'CYBER', 'ULTRAVIOLET', 'GRIMOIRE'];
  names.forEach((n, i) => assert.equal(new URL(shareUrl({ name: 'X' }, '', i)).searchParams.get('palette'), n));
  assert.ok(shareUrl({ name: 'X' }, '', 2).includes('palette=COSMIC+MUFFIN'));
  for (const p of [11, -1, 1.5, '2', null, undefined, NaN]) assert.equal(new URL(shareUrl({ name: 'X' }, '', p)).searchParams.has('palette'), false, String(p));
  assert.equal(shareUrl({ name: 'X', author: 'A' }, 'b-1'), shareUrl({ name: 'X', author: 'A' }, 'b-1', null));
});

import { createShareInfo } from '../js/share.js';
test('shareInfo: a link open sets based-on, and opening anything else clears it', () => {
  const s = createShareInfo();
  assert.equal(s.basedOn + s.galleryName, '');
  s.fromGallery('neon', { name: 'NEON' });
  assert.match(shareUrl({ name: 'X' }, s.basedOn), /based-on=neon/);
  s.reset();                                    // what guard() does at the start of every load
  assert.equal(s.galleryName, '');
  assert.doesNotMatch(shareUrl({ name: 'X' }, s.basedOn), /based-on/);
});
