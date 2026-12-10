// 2.0 alerts, layer 2 (Task 10): the radar converter makes an alert block's video. The file is radar.vid's format with the size
// rule relaxed to "the block's rect halved" (ui/themepack.h parseVideo), cropped centred to the block's aspect.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { buildVideo, cropRect, packLevels, PAL_BYTES, CLIP_FPS, CLIP_HEADER } from '../js/radarvideo.js';

const pal = () => Uint8Array.from({ length: PAL_BYTES }, (_, i) => (i * 37 + 5) & 255);
const frame = (w, h, f) => Uint8Array.from({ length: w * h }, (_, i) => (i * 7 + f * 3) & 15);

test('buildVideo: the UVRV header with w and h as given, version 2, the palette after the header, then the frames', () => {
  const w = 144, h = 114, frames = [frame(w, h, 0), frame(w, h, 1), frame(w, h, 2)], p = pal();
  const b = buildVideo(frames, p, w, h);
  assert.ok(b instanceof Uint8Array);
  assert.deepEqual(Array.from(b.subarray(0, CLIP_HEADER)), [0x55, 0x56, 0x52, 0x56, 2, w, h, CLIP_FPS, 3, 0, 0, 0]);
  assert.deepEqual(Array.from(b.subarray(CLIP_HEADER, CLIP_HEADER + PAL_BYTES)), Array.from(p));
  const fb = Math.ceil((w * h) / 2);
  assert.equal(b.length, CLIP_HEADER + PAL_BYTES + 3 * fb, 'the length is exact');
  assert.deepEqual(Array.from(b.subarray(CLIP_HEADER + PAL_BYTES + fb, CLIP_HEADER + PAL_BYTES + 2 * fb)), Array.from(packLevels(frames[1])));
});

test('buildVideo: an odd w x h packs ceil(w*h/2) bytes a frame; no palette is version 1 (grey levels)', () => {
  const b = buildVideo([frame(3, 5, 0)], null, 3, 5);
  assert.equal(b[4], 1);
  assert.equal(b.length, CLIP_HEADER + 8);
});

test('buildVideo refuses what the device refuses: no frames, a wrong frame size, over 150 frames, over 240x160, a bad palette', () => {
  assert.throws(() => buildVideo([], pal(), 4, 4), /no frames/);
  assert.throws(() => buildVideo([frame(4, 4, 0), frame(4, 3, 0)], pal(), 4, 4), /frame 1/);
  assert.throws(() => buildVideo(Array.from({ length: 151 }, () => frame(2, 2, 0)), pal(), 2, 2), /150/);
  assert.throws(() => buildVideo([frame(242, 2, 0)], pal(), 242, 2), /240x160/);
  assert.throws(() => buildVideo([frame(2, 162, 0)], pal(), 2, 162), /240x160/);
  assert.throws(() => buildVideo([frame(2, 2, 0)], new Uint8Array(30), 2, 2), /palette/);
});

test('cropRect: a 16:9 source into 144x114 keeps the centre, full height, the block\'s aspect', () => {
  const r = cropRect(1920, 1080, 144, 114);
  assert.equal(r.sy, 0); assert.equal(r.sh, 1080);
  assert.ok(Math.abs(r.sw / r.sh - 144 / 114) < 1e-9, 'the aspect of the block');
  assert.ok(Math.abs(r.sx + r.sw / 2 - 960) < 1e-9, 'centred across');
});

test('cropRect: a tall source into a wide block keeps the full width, centred down (vpos moves it)', () => {
  const r = cropRect(600, 1000, 240, 160);
  assert.equal(r.sx, 0); assert.equal(r.sw, 600);
  assert.ok(Math.abs(r.sh - 400) < 1e-9);
  assert.ok(Math.abs(r.sy + r.sh / 2 - 500) < 1e-9);
  assert.equal(cropRect(600, 1000, 240, 160, 0).sy, 0);
  assert.ok(Math.abs(cropRect(600, 1000, 240, 160, 1).sy - 600) < 1e-9);
});

test('cropRect: the square radar crop is the old one (a square block of the smaller side)', () => {
  assert.deepEqual(cropRect(640, 480, 102, 102), { sx: 80, sy: 0, sw: 480, sh: 480 });
});

// Final review I1: the converter keeps only the frames that fit the bytes the theme has left under the videos' total.
import { videoFrameBudget, gifPlan } from '../js/radarvideo.js';
import limitsJson from '../js/limits.json' with { type: 'json' };

test('videoFrameBudget: a full-screen 240x160 clip fits 109 frames in the 2 MiB total, fewer when another video is there', () => {
  const left = limitsJson.MAX_VIDEO_TOTAL;
  assert.equal(videoFrameBudget(240, 160, left), 109);
  assert.equal(CLIP_HEADER + PAL_BYTES + 109 * 19200 <= left, true);
  assert.equal(CLIP_HEADER + PAL_BYTES + 110 * 19200 <= left, false);
  assert.equal(videoFrameBudget(240, 160, left - 500000), Math.floor((left - 500000 - 44) / 19200));
});
test('videoFrameBudget: a small clip is capped at 150 frames, and no room gives 0', () => {
  assert.equal(videoFrameBudget(40, 40, limitsJson.MAX_VIDEO_TOTAL), 150);
  assert.equal(videoFrameBudget(240, 160, 40), 0);
  assert.equal(videoFrameBudget(240, 160, -5), 0);
});
test('gifPlan: a tick cap shortens the plan', () => {
  assert.equal(gifPlan([100, 100, 100, 100, 100, 100, 100, 100, 100, 100], 12).length, 12);
  assert.equal(gifPlan([100, 100, 100, 100, 100, 100, 100, 100, 100, 100], 12, 5).length, 5);
});
