// The designer opens on a builder chooser (2.0 editor or classic), except for gallery links (?theme=<folder>).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { read } from './_util.mjs';
import { wantsChooser } from '../js/chooser.js';

const app = read('web/designer/js/app.js'), html = read('web/designer/index.html');
const GALLERY = 'https://em3ritus.github.io/umbravox-community-themes/';
const chooser = (/<section id="view-choose"[\s\S]*?<\/section>/.exec(html) || [''])[0];

test('wantsChooser: shown unless a valid ?theme= is present', () => {
  assert.equal(wantsChooser(''), true);
  assert.equal(wantsChooser('?theme=slick'), false);
  assert.equal(wantsChooser('?theme='), true);
  assert.equal(wantsChooser('?other=1'), true);
});

test('the chooser is the first visible view; Start starts hidden', () => {
  assert.match(html, /<section id="view-choose" class="view" data-view="choose">/);
  assert.match(html, /<section id="view-start" class="view" data-view="start" hidden>/);
  assert.ok(html.indexOf('id="boot-fail"') < html.indexOf('id="view-choose"'), 'boot-fail sits before the chooser');
});

test('the chooser offers the 2.0 editor, the classic designer, help and the gallery', () => {
  const v2 = (/<a[^>]*href="\.\/v2\/"[\s\S]*?<\/a>/.exec(chooser) || [''])[0];
  assert.match(v2, /2\.0 editor/);
  assert.match(v2, /Waveshare 3\.5" only/);
  const classic = (/<div class="card[^"]*"[^>]*>(?:(?!<div class="card)[\s\S])*?id="choose-classic"[\s\S]*?<\/div>/.exec(chooser) || [''])[0];
  assert.match(classic, /CYD/);
  assert.match(classic, /2\.8"/);
  assert.match(chooser, /<button type="button" class="btn[^"]*" id="choose-classic">/);
  assert.match(chooser, /href="\.\/v2\/help\.html"/);
  assert.ok(chooser.includes(`href="${GALLERY}"`), 'gallery link');
});

test('the header 2.0 link is a button, not a step', () => {
  assert.match(html, /<a class="btn go[^"]*" href="\.\/v2\/">Waveshare 2\.0 themes<\/a>/);
  assert.doesNotMatch(html, /<a class="step" href="\.\/v2\/">/);
  assert.match(html, /<button type="button" class="step" data-view="start"/);
});

test('app.js picks the first view with wantsChooser and wires the classic button', () => {
  assert.match(app, /import \{ wantsChooser \} from '\.\/chooser\.js';/);
  assert.match(app, /show\(wantsChooser\(location\.search\) \? 'choose' : 'start'\)/);
  assert.match(app, /\$\('choose-classic'\)\.addEventListener\('click', \(\) => show\('start'\)\)/);
});

test('the chooser makes no promise of a way back the classic wizard does not have', () => {
  assert.doesNotMatch(chooser, /come back/i);
  assert.match(chooser, /Not sure\?/);
});
