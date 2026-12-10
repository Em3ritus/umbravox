// The radar clip: what the designer turns a video into so the Waveshare preview can play it in the radar. The same
// format the board plays (ui/scan_render.h RadarVideo, made by tools/video2radar.py): 102x102 px, 12 fps, 16 grey
// levels, two pixels per byte with the high nibble first. This module is pure (no DOM); the browser step that fills
// frames from a <video> element is `grabFrames`, kept at the bottom.
export const CLIP_SIZE = 102;
export const CLIP_FPS = 12;
export const MAX_BYTES = 786432;                                   // the wasm's clip buffer (bridge.cpp)
export const FRAME_BYTES = Math.ceil(CLIP_SIZE * CLIP_SIZE / 2);   // 5202
export const CLIP_MIN = 24;                                         // the device takes any square clip from 24 to 102 (a smaller radar)
export const frameBytes = (side) => Math.ceil(side * side / 2);
export const MAX_FRAMES = Math.floor(MAX_BYTES / FRAME_BYTES);     // 151; capped at 150 = 12.5 s
export const PAL_BYTES = 32;                                       // version 2: 16 RGB565 colours, little-endian
export const MAX_COLOUR_FRAMES = 149;                              // 12 + 32 + 149 frames is the most that fits the 780312-byte limit

// BT.601 luma of an RGBA buffer (the weights ffmpeg's gray uses), one byte per pixel.
export function lumaFromRgba(rgba) {
  const n = rgba.length >> 2, g = new Uint8Array(n);
  for (let i = 0; i < n; i++) g[i] = Math.round(0.299 * rgba[4 * i] + 0.587 * rgba[4 * i + 1] + 0.114 * rgba[4 * i + 2]);
  return g;
}

// Gray (0..255) to 16 levels: `black` becomes 0, `white` becomes 15, clamped.
export function levelsFromGray(gray, black = 24, white = 235) {
  if (!(white > black)) throw new Error('the white point must be above the black point');
  const out = new Uint8Array(gray.length), span = white - black;
  for (let i = 0; i < gray.length; i++) {
    const q = Math.min(1, Math.max(0, (gray[i] - black) / span));
    out[i] = Math.round(q * 15);
  }
  return out;
}

// Two levels per byte, high nibble first; an odd count is padded with a 0 nibble.
export function packLevels(levels) {
  const out = new Uint8Array((levels.length + 1) >> 1);
  for (let i = 0; i < levels.length; i += 2) out[i >> 1] = (levels[i] << 4) | (i + 1 < levels.length ? levels[i + 1] : 0);
  return out;
}

// Frames of CLIP_SIZE*CLIP_SIZE levels each -> the clip the wasm takes.
export function buildClip(frames, palette = null) {
  if (!frames.length) throw new Error('no frames');
  if (palette && palette.length !== PAL_BYTES) throw new Error(`the clip palette must be ${PAL_BYTES} bytes`);
  const most = palette ? MAX_COLOUR_FRAMES : Math.min(150, MAX_FRAMES);
  if (frames.length > most) throw new Error(`too many frames (${frames.length}; at most ${most}${palette ? ' with colours' : ''})`);
  const data = new Uint8Array(frames.length * FRAME_BYTES);
  frames.forEach((f, k) => {
    if (f.length !== CLIP_SIZE * CLIP_SIZE) throw new Error(`frame ${k} is the wrong size (${f.length} px)`);
    data.set(packLevels(f), k * FRAME_BYTES);
  });
  const clip = { w: CLIP_SIZE, h: CLIP_SIZE, frames: frames.length, fps: CLIP_FPS, data };
  if (palette) clip.palette = Uint8Array.from(palette);
  return clip;
}

// radar.vid: the file a pack carries (ui/themepack.h parseClip): 'U','V','R','V', version 1, w, h, fps, frames (u16 LE),
// two reserved zero bytes, then the frames. Version 2 puts a 32-byte palette (16 RGB565, little-endian) after the header
// and the 4-bit pixels index it, keeping the video's own colours; version 1 is grey levels in the theme's colours.
export const CLIP_HEADER = 12;
export const MAX_CLIP_FILE = CLIP_HEADER + 150 * FRAME_BYTES;      // 780312, limits.json MAX_CLIP

export function clipFile(c) {
  const why = validateClip(c);
  if (why) throw new Error(why);
  const head = CLIP_HEADER + (c.palette ? PAL_BYTES : 0);
  const out = new Uint8Array(head + c.data.length);
  out.set([0x55, 0x56, 0x52, 0x56, c.palette ? 2 : 1, c.w, c.h, c.fps, c.frames & 255, c.frames >> 8, 0, 0]);
  if (c.palette) out.set(c.palette, CLIP_HEADER);
  out.set(c.data, head);
  return out;
}

// A radar.vid back into a clip, with the same refusals as the device's parser. Throws Error(reason).
export function readClipFile(b) {
  if (!b || b.length < CLIP_HEADER) throw new Error('radar.vid is too short');
  if (b[0] !== 0x55 || b[1] !== 0x56 || b[2] !== 0x52 || b[3] !== 0x56) throw new Error('radar.vid is not a UVRV file');
  if (b[4] !== 1 && b[4] !== 2) throw new Error('radar.vid version is not 1 or 2');
  const colour = b[4] === 2;
  if (b[5] !== b[6]) throw new Error('radar.vid must be square');
  if (b[5] < CLIP_MIN || b[5] > CLIP_SIZE) throw new Error(`radar.vid must be ${CLIP_MIN}x${CLIP_MIN} to ${CLIP_SIZE}x${CLIP_SIZE}`);
  if (b[7] < 1 || b[7] > 30) throw new Error('radar.vid fps must be 1 to 30');
  const head = CLIP_HEADER + (colour ? PAL_BYTES : 0);
  if (b.length < head) throw new Error('radar.vid is too short');
  const frames = b[8] | (b[9] << 8);
  const most = colour && b[5] === CLIP_SIZE ? MAX_COLOUR_FRAMES : 150;
  if (frames < 1 || frames > most) throw new Error('radar.vid frames must be 1 to ' + most);
  if (b[10] || b[11]) throw new Error('radar.vid reserved bytes are not zero');
  if (b.length !== head + frames * frameBytes(b[5])) throw new Error('radar.vid length does not match its frames');
  const clip = { w: b[5], h: b[6], frames, fps: b[7], data: Uint8Array.from(b.subarray(head)) };
  if (colour) clip.palette = Uint8Array.from(b.subarray(CLIP_HEADER, head));
  return clip;
}

// null when the clip is playable, else why not.
export function validateClip(c) {
  if (!c || c.w !== c.h || c.w < CLIP_MIN || c.w > CLIP_SIZE) return `the clip must be square, ${CLIP_MIN}x${CLIP_MIN} to ${CLIP_SIZE}x${CLIP_SIZE}`;
  if (!(c.frames >= 1)) return 'the clip has no frames';
  if (!(c.fps >= 1 && c.fps <= 30)) return 'the clip fps must be 1 to 30';
  if (c.data.length !== c.frames * frameBytes(c.w)) return `the clip has ${c.data.length} bytes, expected ${c.frames * frameBytes(c.w)}`;
  if (c.data.length > MAX_BYTES) return 'the clip is over the size limit';
  if (c.palette) {
    if (c.palette.length !== PAL_BYTES) return `the clip palette must be ${PAL_BYTES} bytes`;
    if (c.w === CLIP_SIZE && c.frames > MAX_COLOUR_FRAMES) return `a colour clip has at most ${MAX_COLOUR_FRAMES} frames`;
  }
  return null;
}

// ---- 2.0 alerts, layer 2: an alert block's video -------------------------------------------------------------------
// video/<name>.vid (ui/themepack.h parseVideo): radar.vid's format with the size rule "the block's rect halved", any aspect:
// w x h exactly, w <= 240, h <= 160, 1 to 150 frames at CLIP_FPS. Each frame is ceil(w*h/2) bytes (two pixels a byte, high
// nibble first, packed over the whole frame). `frames`: w*h levels (no palette: version 1, grey in the theme's colours) or
// palette indexes (palette: 32 bytes, version 2). Returns the file's bytes; throws Error(reason) on what the device refuses.
export const VIDEO_MAX_W = 240, VIDEO_MAX_H = 160, VIDEO_MAX_FRAMES = 150;
// How many frames of a w x h video fit in `bytesLeft` (what is left of the theme's video total, v2lim::MAX_VIDEO_TOTAL, after
// the other videos), counting the 44-byte header and palette; at most VIDEO_MAX_FRAMES, 0 when not even one fits.
export function videoFrameBudget(w, h, bytesLeft) {
  const room = bytesLeft - CLIP_HEADER - PAL_BYTES;
  return room <= 0 ? 0 : Math.min(VIDEO_MAX_FRAMES, Math.floor(room / Math.ceil((w * h) / 2)));
}
export function buildVideo(frames, palette, w, h) {
  if (!frames || !frames.length) throw new Error('no frames');
  if (!(Number.isInteger(w) && Number.isInteger(h) && w >= 1 && h >= 1 && w <= VIDEO_MAX_W && h <= VIDEO_MAX_H)) throw new Error(`a video is 1x1 to ${VIDEO_MAX_W}x${VIDEO_MAX_H}`);
  if (frames.length > VIDEO_MAX_FRAMES) throw new Error(`too many frames (${frames.length}; at most ${VIDEO_MAX_FRAMES})`);
  if (palette && palette.length !== PAL_BYTES) throw new Error(`the video palette must be ${PAL_BYTES} bytes`);
  const fb = Math.ceil((w * h) / 2), head = CLIP_HEADER + (palette ? PAL_BYTES : 0);
  const out = new Uint8Array(head + frames.length * fb);
  out.set([0x55, 0x56, 0x52, 0x56, palette ? 2 : 1, w, h, CLIP_FPS, frames.length & 255, frames.length >> 8, 0, 0]);
  if (palette) out.set(palette, CLIP_HEADER);
  frames.forEach((f, k) => {
    if (f.length !== w * h) throw new Error(`frame ${k} is the wrong size (${f.length} px, want ${w * h})`);
    out.set(packLevels(f), head + k * fb);
  });
  return out;
}

// The source rect a w x h target takes from a srcW x srcH picture: the largest of the target's aspect, centred across, and
// `vpos` (0 top .. 1 bottom) down the spare height. A square target is the radar clip's old crop.
export function cropRect(srcW, srcH, w, h, vpos = 0.5) {
  if (srcW * h > srcH * w) { const sw = (srcH * w) / h; return { sx: (srcW - sw) / 2, sy: 0, sw, sh: srcH }; }
  const sh = (srcW * h) / w;
  return { sx: 0, sy: (srcH - sh) * vpos, sw: srcW, sh };
}

// ---- colour -------------------------------------------------------------------------------------------------------
// The captured frames are RGBA; they become either grey levels (greyFrames, painted in the theme's colours) or indexes
// into one 16-colour palette for the whole clip (quantizeColour, kept as the video's own colours).
export function greyFrames(rgbaFrames, black = 24, white = 235) {
  return rgbaFrames.map((f) => levelsFromGray(lumaFromRgba(f), black, white));
}

const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];       // 4x4 ordered dither: depends on position only, so it does not shimmer from frame to frame
const W3 = [3, 4, 2];                                                         // how much an error in R, G, B shows

// One palette for all frames by median cut over the colours actually used (counted at RGB565, the board's depth),
// then every pixel -> nearest palette entry, optionally with ordered dithering. Deterministic. Returns
// { palette: Uint8Array(32) (16 RGB565, little-endian), frames: Uint8Array(w*h) of indexes 0..15 per frame }.
// width/height: the frames' size (the radar clip's 102x102 by default); colours: how many to pick (the palette is always 16).
export function quantizeColour(rgbaFrames, { dither = true, strength = 20, width = CLIP_SIZE, height = width, colours = 16 } = {}) {
  const n = width * height;
  const hist = new Map();                                                     // rgb565 -> count
  const to565 = (r, g, b) => ((Math.round(r * 31 / 255) << 11) | (Math.round(g * 63 / 255) << 5) | Math.round(b * 31 / 255));
  for (const f of rgbaFrames) for (let i = 0; i < n; i++) { const k = to565(f[4 * i], f[4 * i + 1], f[4 * i + 2]); hist.set(k, (hist.get(k) || 0) + 1); }
  const expand = (k) => [((k >> 11) & 31) * 255 / 31, ((k >> 5) & 63) * 255 / 63, (k & 31) * 255 / 31];
  const entries = [...hist.entries()].sort((a, b) => a[0] - b[0]).map(([k, c]) => ({ k, c, rgb: expand(k) }));
  let boxes = [entries];
  const spread = (box) => { let best = 0, ch = 0; for (let c = 0; c < 3; c++) { let lo = 255, hi = 0; for (const e of box) { lo = Math.min(lo, e.rgb[c]); hi = Math.max(hi, e.rgb[c]); } const s = (hi - lo) * W3[c]; if (s > best) { best = s; ch = c; } } return { best, ch }; };
  while (boxes.length < colours) {
    let pick = -1, score = 0, pch = 0;
    boxes.forEach((b, i) => { if (b.length < 2) return; const { best, ch } = spread(b); const s = best * b.reduce((t, e) => t + e.c, 0); if (s > score) { score = s; pick = i; pch = ch; } });
    if (pick < 0) break;
    const b = boxes[pick].slice().sort((x, y) => x.rgb[pch] - y.rgb[pch] || x.k - y.k);
    const total = b.reduce((t, e) => t + e.c, 0);
    let acc = 0, cut = 1;
    for (let i = 0; i < b.length - 1; i++) { acc += b[i].c; cut = i + 1; if (acc * 2 >= total) break; }
    boxes.splice(pick, 1, b.slice(0, cut), b.slice(cut));
  }
  const pal565 = boxes.map((b) => {
    let t = 0, r = 0, g = 0, bl = 0;
    for (const e of b) { t += e.c; r += e.rgb[0] * e.c; g += e.rgb[1] * e.c; bl += e.rgb[2] * e.c; }
    return to565(r / t, g / t, bl / t);
  });
  while (pal565.length < 16) pal565.push(pal565[0]);
  const palette = new Uint8Array(PAL_BYTES);
  pal565.forEach((k, i) => { palette[2 * i] = k & 255; palette[2 * i + 1] = k >> 8; });
  const pr = pal565.map(expand);
  const nearest = (r, g, b) => { let bi = 0, bd = Infinity; for (let i = 0; i < 16; i++) { const d = W3[0] * (pr[i][0] - r) ** 2 + W3[1] * (pr[i][1] - g) ** 2 + W3[2] * (pr[i][2] - b) ** 2; if (d < bd) { bd = d; bi = i; } } return bi; };
  const cache = new Map();
  const frames = rgbaFrames.map((f) => {
    const out = new Uint8Array(n);
    for (let i = 0; i < n; i++) {
      const r = f[4 * i], g = f[4 * i + 1], b = f[4 * i + 2];
      if (dither) {
        const bias = ((BAYER[(i % width & 3) + 4 * (Math.floor(i / width) & 3)] + 0.5) / 16 - 0.5) * strength;
        out[i] = nearest(r + bias, g + bias, b + bias);
      } else {
        const k = to565(r, g, b);
        let v = cache.get(k); if (v === undefined) { v = nearest(r, g, b); cache.set(k, v); }
        out[i] = v;
      }
    }
    return out;
  });
  return { palette, frames };
}

// Browser only: seek a <video> through its length at CLIP_FPS, crop it to the target's aspect (cropRect: centred across,
// `vpos` 0..1 from the top to the bottom of the spare height) and scale it to width x height (the radar clip's CLIP_SIZE
// square by default; an alert block's video is its rect halved). Resolves to an array of RGBA frames.
// onProgress(done, total) is called after each frame. Never touched by the Node tests.
export async function grabFrames(video, { vpos = 0.5, maxSeconds = 12, maxFrames = 150, onProgress, width = CLIP_SIZE, height = width } = {}) {
  const cv = document.createElement('canvas'); cv.width = width; cv.height = height;
  const ctx = cv.getContext('2d', { willReadFrequently: true });
  ctx.imageSmoothingEnabled = true; ctx.imageSmoothingQuality = 'high';
  if (!video.videoWidth || !video.videoHeight) throw new Error('this browser cannot show the picture of this video (some codecs, like HEVC, only play with sound here): try another browser, or convert it to H.264 or a GIF');
  const { sx, sy, sw, sh } = cropRect(video.videoWidth, video.videoHeight, width, height, vpos);
  const secs = Math.min(video.duration, maxSeconds), total = Math.max(1, Math.min(150, maxFrames, Math.floor(secs * CLIP_FPS)));
  const frames = [];
  for (let k = 0; k < total; k++) {
    await new Promise((res, rej) => {
      const ok = () => { video.removeEventListener('error', bad); res(); };
      const bad = () => { video.removeEventListener('seeked', ok); rej(new Error('the browser could not read this video')); };
      video.addEventListener('seeked', ok, { once: true }); video.addEventListener('error', bad, { once: true });
      video.currentTime = Math.min(video.duration - 0.001, k / CLIP_FPS);
    });
    ctx.drawImage(video, sx, sy, sw, sh, 0, 0, width, height);
    frames.push(Uint8ClampedArray.from(ctx.getImageData(0, 0, width, height).data));
    if (onProgress) onProgress(k + 1, total);
  }
  return frames;
}

// ---- GIF ---------------------------------------------------------------------------------------------------------
// A <video> element cannot play a GIF, so the browser's ImageDecoder (WebCodecs) reads it frame by frame. `delaysMs` is each
// GIF frame's display time; the result is the GIF frame index showing at each 12 fps tick, cut at 12 s. A zero or missing
// delay counts as 100 ms, as browsers treat it.
export function gifPlan(delaysMs, maxSeconds = 12, maxTicks = 150) {
  if (!delaysMs.length) throw new Error('no frames');
  const d = delaysMs.map((x) => (x > 0 ? x : 100));
  const total = d.reduce((a, b) => a + b, 0);
  const ticks = Math.max(1, Math.min(Math.floor(maxSeconds * CLIP_FPS), 150, maxTicks, Math.ceil(total * CLIP_FPS / 1000 - 1e-9)));
  const out = [];
  let idx = 0, end = d[0];
  for (let k = 0; k < ticks; k++) {
    const t = k * 1000 / CLIP_FPS;
    while (idx < d.length - 1 && t >= end - 1e-9) { idx++; end += d[idx]; }
    out.push(idx);
  }
  return out;
}

export function isGifFile(f) { return !!f && (f.type === 'image/gif' || /\.gif$/i.test(f.name || '')); }

export const gifSupported = () => typeof ImageDecoder !== 'undefined';

// Same crop and size as grabFrames ({width, height}: the radar clip's square by default), from a GIF File.
export async function grabGifFrames(file, { vpos = 0.5, maxFrames = 150, onProgress, width = CLIP_SIZE, height = width } = {}) {
  if (!gifSupported()) throw new Error('this browser cannot read GIFs (use Chrome, Edge or Safari, or convert it to a video)');
  const dec = new ImageDecoder({ data: file.stream(), type: 'image/gif' });
  try {
    await dec.tracks.ready;
    const n = dec.tracks.selectedTrack.frameCount;
    const imgs = [], delays = [];
    for (let i = 0; i < n; i++) {                                   // decode each frame once; the decoder composites it
      const { image } = await dec.decode({ frameIndex: i });
      delays.push(image.duration ? image.duration / 1000 : 0);
      imgs.push(image);
    }
    const plan = gifPlan(delays, 12, maxFrames);
    const cv = document.createElement('canvas'); cv.width = width; cv.height = height;
    const ctx = cv.getContext('2d', { willReadFrequently: true });
    ctx.imageSmoothingEnabled = true; ctx.imageSmoothingQuality = 'high';
    const { sx, sy, sw, sh } = cropRect(imgs[0].displayWidth, imgs[0].displayHeight, width, height, vpos);
    const frames = [];
    for (let k = 0; k < plan.length; k++) {
      ctx.fillStyle = '#000'; ctx.fillRect(0, 0, width, height);   // transparent pixels read as black
      ctx.drawImage(imgs[plan[k]], sx, sy, sw, sh, 0, 0, width, height);
      frames.push(Uint8ClampedArray.from(ctx.getImageData(0, 0, width, height).data));
      if (onProgress) onProgress(k + 1, plan.length);
    }
    imgs.forEach((i) => i.close());
    return frames;
  } finally { dec.close(); }
}

// The clip at another square side (the placed radar's radius: drawn 2x, it fills the disc). Grey levels are area
// averaged; a colour clip's pixels are palette indices, so they are sampled at each target pixel's centre, never
// averaged. A new clip is returned; the one passed in is not changed (the draft keeps its original).
export function resizeClip(c, side) {
  if (c.w === side) return c;
  if (!(side >= CLIP_MIN && side <= CLIP_SIZE)) throw new Error(`a clip side must be ${CLIP_MIN} to ${CLIP_SIZE}`);
  const W = c.w, fbIn = frameBytes(W), fbOut = frameBytes(side);
  const data = new Uint8Array(c.frames * fbOut);
  const lv = new Uint8Array(W * W), out = new Uint8Array(side * side);
  for (let f = 0; f < c.frames; f++) {
    const src = c.data.subarray(f * fbIn, (f + 1) * fbIn);
    for (let i = 0; i < W * W; i++) lv[i] = (i & 1) ? src[i >> 1] & 15 : src[i >> 1] >> 4;
    for (let ty = 0; ty < side; ty++) {
      for (let tx = 0; tx < side; tx++) {
        if (c.palette) {
          const sx = Math.min(W - 1, Math.floor(((tx + 0.5) * W) / side)), sy = Math.min(W - 1, Math.floor(((ty + 0.5) * W) / side));
          out[ty * side + tx] = lv[sy * W + sx];
          continue;
        }
        const x0 = Math.floor((tx * W) / side), x1 = Math.max(x0 + 1, Math.floor(((tx + 1) * W) / side));
        const y0 = Math.floor((ty * W) / side), y1 = Math.max(y0 + 1, Math.floor(((ty + 1) * W) / side));
        let sum = 0, n = 0;
        for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) { sum += lv[y * W + x]; n++; }
        out[ty * side + tx] = Math.round(sum / n);
      }
    }
    data.set(packLevels(out), f * fbOut);
  }
  const r = { w: side, h: side, frames: c.frames, fps: c.fps, data };
  if (c.palette) r.palette = Uint8Array.from(c.palette);
  return r;
}
