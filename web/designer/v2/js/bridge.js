// Designer 2.0 viewer: the uv2_* wasm exports as plain JS. It decides nothing: load hands the files over and reports the
// loader's own verdict. Browser and node (no DOM) both use it.
import { ROLES } from '../../js/palette.js';
const W = 480, H = 320;
const STATUS = ['green', 'amber', 'red'];
export const ALERT_LINES = ['eye', 'name', 'why', 'device', 'conf'];   // a placed alert line's names, in the loader's order (v2theme::AW_*)

// One row of the problem list: `<file> · item <n> · <key>: <reason>`, each part only when set.
export function problemLine(p) {
  const parts = [];
  if (p.file) parts.push(p.file);
  if (p.item >= 0) parts.push(`item ${p.item}`);
  if (p.key) parts.push(p.key);
  return (parts.length ? parts.join(' \u00b7 ') + ': ' : '') + p.reason;
}

export function createV2(M) {
  const str = (p) => M.UTF8ToString(p);
  const enc = new TextEncoder();
  const cstr = (s) => { const b = enc.encode(s), p = M._malloc(b.length + 1); M.HEAPU8.set(b, p); M.HEAPU8[p + b.length] = 0; return p; };

  function load(files) {
    M._uv2_clear();
    for (const [path, e] of files) {
      const sp = cstr(path), dp = M._malloc(Math.max(1, e.bytes.length));
      M.HEAPU8.set(e.bytes, dp);
      M._uv2_add_file(sp, dp, e.bytes.length, e.size);
      M._free(sp); M._free(dp);
    }
    const ok = M._uv2_load() === 1;
    const why = str(M._uv2_why());
    const problems = [];
    if (!ok) for (let i = 0; i < M._uv2_problem_count(); i++) problems.push(JSON.parse(str(M._uv2_problem(i))));
    const more = !ok && M._uv2_problems_more() === 1;
    const drawable = M._uv2_drawable() === 1;
    if (!drawable) return { ok, why, drawable, problems, more, name: '', author: '', screens: [], start: -1 };
    const screens = [];
    for (let i = 0; i < M._uv2_screen_count(); i++) screens.push({ id: str(M._uv2_screen_id(i)), engine: M._uv2_screen_engine(i) });
    return { ok, why, drawable, problems, more, name: str(M._uv2_name()), author: str(M._uv2_author()), screens, start: M._uv2_start() };
  }

  function render(i, palette) { return pixels(M._uv2_render(i, palette)); }

  function pixels(p) {
    if (!p) return null;
    const src = new Uint16Array(M.HEAPU8.buffer, p, W * H);
    const data = new Uint8ClampedArray(W * H * 4);
    for (let k = 0; k < W * H; k++) {
      const v = src[k], r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
      data[k * 4] = (r << 3) | (r >> 2); data[k * 4 + 1] = (g << 2) | (g >> 4); data[k * 4 + 2] = (b << 3) | (b >> 2); data[k * 4 + 3] = 255;
    }
    return typeof ImageData !== 'undefined' ? new ImageData(data, W, H) : { width: W, height: H, data };
  }

  function meter(i, palette) {
    const s = M._uv2_meter(i, palette);
    if (s < 0 || s > 2) return null;
    const [entry, slow, budgetEntry, budgetSlow, avg, budgetAvg] = [0, 1, 2, 3, 4, 5].map((k) => M._uv2_meter_value(k));
    return { status: STATUS[s], entry, slow, avg, budgetEntry, budgetSlow, budgetAvg };
  }

  // The alert estimate of Scan screen i (bridge uv2_alert_meter, the board meter's ~ ratios): {low, med, high, worst, budgetAvg}; null
  // for a screen that is not a Scan screen or holds no alert block.
  function alertMeter(i, palette) {
    if (M._uv2_alert_meter(i, palette) !== 1) return null;
    const [low, med, high, worst, budgetAvg] = [0, 1, 2, 3, 4].map((k) => M._uv2_alert_value(k));
    return { low, med, high, worst, budgetAvg };
  }

  // 2.0 alerts, layer 2: the static preview's Fire alert (bridge uv2_render_alert, v2view::drawAlert): screen i with the sample's
  // alert at `level` (0 LOW, 1 MED, 2 HIGH) at alert age `ms` on the runner's timeline; outAt >= 0: dismissed then, so later ms
  // draw the out (then the screen without the alert). null on bad arguments.
  function renderAlert(i, palette, level, ms, outAt) { return pixels(M._uv2_render_alert(i, palette, level | 0, Math.max(0, Math.round(ms)) >>> 0, outAt < 0 ? -1 : Math.round(outAt) | 0)); }
  // The video alert block screen i shows at `level`: {inMs, outMs} as the runner plays them (cut: 0); null when none shows there.
  function alertTiming(i, level) {
    if (M._uv2_alert_timing(i, level | 0) !== 1) return null;
    return { inMs: M._uv2_alert_timing_value(0), outMs: M._uv2_alert_timing_value(1) };
  }
  // The smallest rect of a placed alert line (the loader's scanr::alertLineMin): line 'eye' | 'name' | 'why' | 'device' | 'conf',
  // font: its index in theme.json's fonts (-1: the 5x7). {w, h}; null for a bad line or a font that is not loaded.
  function lineMin(line, font = -1) {
    const i = ALERT_LINES.indexOf(line);
    if (i < 0) return null;
    const v = M._uv2_alert_line_min(i, font | 0);
    return v < 0 ? null : { w: v & 0xFFFF, h: v >>> 16 };
  }

  function palettes() {
    return Array.from({ length: M._uv2_palette_count() }, (_, i) => str(M._uv2_palette_name(i)));
  }

  // The blocks of screen i in draw order (later = on top): the loader's absolute rect, the group holding it (index in this
  // list, -1 none) and its place in the screen file (item in "blocks", child inside a group, -1 none).
  function blocks(i) {
    const n = M._uv2_block_count(i), p = n > 0 ? M._uv2_blocks(i) : 0;
    if (!p) return [];
    const a = new Int32Array(M.HEAPU8.buffer, p, n * 8), out = [];
    for (let k = 0; k < n; k++) {
      const [type, x, y, w, h, group, item, child] = a.subarray(k * 8, k * 8 + 8);
      out.push({ type, x, y, w, h, group, item, child });
    }
    return out;
  }

  // The navigation map as the device's rule sees it: every tap / hold that opens a screen, and which screens the start reaches.
  function nav() {
    const n = M._uv2_edge_count(), p = n > 0 ? M._uv2_edges() : 0, edges = [], reachable = [];
    if (p) {
      const a = new Int32Array(M.HEAPU8.buffer, p, n * 4);
      for (let k = 0; k < n; k++) edges.push({ from: a[k * 4], to: a[k * 4 + 1], block: a[k * 4 + 2], hold: a[k * 4 + 3] === 1 });
    }
    for (let i = 0; i < M._uv2_screen_count(); i++) reachable.push(M._uv2_reachable(i) === 1);
    return { edges, reachable };
  }

  const json = (p) => { try { return JSON.parse(str(p)); } catch { return []; } };
  const modes = (i) => json(M._uv2_screen_modes(i));
  const listFields = (i, k) => json(M._uv2_list_fields(i, k));

  function renderMode(i, palette, mode) {
    const mp = cstr(mode ?? '');
    try { return pixels(M._uv2_render_mode(i, palette, mp)); } finally { M._free(mp); }
  }

  // One bool per block of screen i: shown with `mode` forced on in the sample scene ('' = as is). [] for a bad mode.
  function shown(i, palette, mode) {
    const mp = cstr(mode ?? '');
    try {
      const n = M._uv2_block_count(i), p = n > 0 ? M._uv2_shown(i, palette, mp) : 0;
      return p ? Array.from(M.HEAPU8.subarray(p, p + n), (v) => v === 1) : [];
    } finally { M._free(mp); }
  }

  // The 20 colour roles at palette p, in ROLES order: {role, rgb565, css '#rrggbb'} (the device's own values); [] for a bad palette.
  function roleColours(p) {
    const out = [];
    for (let i = 0; i < ROLES.length; i++) {
      const v = M._uv2_role_rgb(p, i);
      if (v < 0) return [];
      const r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31, x = (n) => n.toString(16).padStart(2, '0');
      out.push({ role: ROLES[i], rgb565: v, css: '#' + x((r << 3) | (r >> 2)) + x((g << 2) | (g >> 4)) + x((b << 3) | (b >> 2)) });
    }
    return out;
  }

  // Try it: the device's touch loop run on the loaded theme, one sample at a time (ui/v2/tryit.h). Ends on any load.
  const RESULT = ['none', 'moved', 'device'];
  const tryit = {
    begin: (palette) => M._uv2_try_begin(palette) === 1,
    step: (now, down, x, y) => RESULT[M._uv2_try_step(now >>> 0, down ? 1 : 0, x | 0, y | 0)] ?? 'none',
    // A copy of the 480x320 RGB565 frame (valid after later steps); null when no try runs.
    frame: () => { const p = M._uv2_try_frame(); return p ? new Uint16Array(M.HEAPU8.buffer.slice(p, p + W * H * 2)) : null; },
    screen: () => M._uv2_try_screen(),
    ring: () => M._uv2_try_ring() === 1,
    canBack: () => M._uv2_try_can_back() === 1,
    note: () => str(M._uv2_try_note()),
    back: () => M._uv2_try_back(),
    restart: () => M._uv2_try_restart(),
    end: () => M._uv2_try_end(),
    // Fire an alert in the sample scene: level 0 LOW, 1 MED, 2 HIGH, -1 off; `now` is the clock of step. False for a bad level or no try.
    alert: (level, now) => M._uv2_try_alert(level | 0, now >>> 0) === 1,
    // True while a fired alert is up (a tap on it takes it down, as the board dismisses it).
    alertOn: () => M._uv2_try_alert_on() === 1,
    // Take the fired alert down at `now` as a tap on it does, so its out plays (the Fire alert timeline); as step's result.
    dismiss: (now) => RESULT[M._uv2_try_dismiss(now >>> 0)] ?? 'none',
  };

  return { load, render, tryit, meter, alertMeter, palettes, blocks, roleColours, nav, modes, renderMode, shown, listFields, renderAlert, alertTiming, lineMin };
}
