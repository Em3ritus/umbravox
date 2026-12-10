// Designer 2.0: Try it. Feeds pointer samples to the device's touch loop (v2.tryit) once per animation frame and paints
// what the device draws. Everything the browser supplies (raf, clock, document) is injected so node tests can drive it.
const LEVELS = { off: -1, low: 0, med: 1, high: 2 };
// 2.0 alerts, layer 2: a fired video alert is held this long after its in, then dismissed (as a tap) so its out plays.
export const HOLD_MS = 2000;
// timing(level) (optional): the shown screen's video alert at that level, {inMs, outMs} (bridge alertTiming), or null (a rite
// or a clip: it stays up until tapped, layer 1).
export function createTryIt({ tryit, draw, onState, raf, caf, now, doc, timing }) {
  let on = false, fired = 'off', id = 0, down = false, x = 0, y = 0, note = '', last = '';
  let dismissAt = null, lastFired = null, replayable = false, outMs = 0, animUntil = -Infinity;   // animUntil: draw every frame until then (an out)   // the Fire alert timeline: when the hold ends; what Replay fires
  let latch = null, wasDown = false, lastRing = false, lastDraw = -Infinity;   // latch: a press that came and went inside one frame
  const IDLE_MS = 100;                       // nothing happening: repaint at 10 Hz (the radar still moves), not at the display rate
  const emit = () => {
    const s = { screenId: on ? tryit.screen() : -1, note, ring: on && tryit.ring(), running: on, alert: on ? fired : 'off', canBack: on && tryit.canBack(), replay: on && replayable };
    const k = JSON.stringify(s);
    if (k !== last) { last = k; onState(s); }
  };
  const RANK = { none: 0, moved: 1, device: 2 };
  const feed = (t, d, px, py) => {
    const r = tryit.step(t, d, px, py);
    if (r === 'device') note = tryit.note(); else if (r === 'moved') note = '';
    return r;
  };
  const tick = () => {
    if (!on) return;
    const t = now();
    let r;
    if (latch && !down) {                    // pressed and released between two frames: the board's touch loop must still see both edges
      r = feed(t, true, latch[0], latch[1]);
      const r2 = feed(t + 1, false, x, y);
      if (RANK[r2] > RANK[r]) r = r2;
    } else r = feed(t, down, x, y);
    latch = null;
    if (dismissAt !== null && t >= dismissAt) {   // the hold is over: dismiss as a tap would, so the out plays
      dismissAt = null;
      if (tryit.alertOn()) { const r2 = tryit.dismiss(t); if (RANK[r2] > RANK[r]) r = r2; animUntil = t + outMs + 100; }
    }
    if (fired !== 'off' && !tryit.alertOn()) { fired = 'off'; note = ''; dismissAt = null; if (animUntil < t) animUntil = t + outMs + 100; }   // a tap dismissed the alert (the board's alert gate)
    const ring = tryit.ring();
    if (r !== 'none' || down || wasDown || ring || lastRing || (replayable && (fired !== 'off' || t < animUntil)) || t - lastDraw >= IDLE_MS) {   // a video alert: every frame
      const f = tryit.frame();
      if (f) draw(f);
      lastDraw = t;
    }
    wasDown = down; lastRing = ring;
    emit();
    if (on) id = raf(tick);
  };
  const hide = () => { if (doc.visibilityState === 'hidden') stop(); };
  function start(palette) {
    stop();
    if (!tryit.begin(palette)) return false;
    on = true; down = false; latch = null; wasDown = false; lastRing = false; lastDraw = now(); note = ''; last = ''; fired = 'off';
    dismissAt = null; lastFired = null; replayable = false;
    doc.addEventListener('visibilitychange', hide);
    const f = tryit.frame(); if (f) draw(f);
    emit();
    id = raf(tick);
    return true;
  }
  function stop() {
    if (!on) return;
    on = false; caf(id); doc.removeEventListener('visibilitychange', hide);
    tryit.end(); fired = 'off'; note = ''; down = false; latch = null; dismissAt = null; replayable = false;
    emit();
  }
  return {
    start, stop,
    // type: down | move | up | cancel (the touch was withdrawn: no tap) | release (capture or focus lost: ends a hold, a tap already made stays).
    pointer(type, px, py) {
      if (!on) return;
      if (type === 'release') { down = false; return; }
      x = Math.min(479, Math.max(0, Math.round(px))); y = Math.min(319, Math.max(0, Math.round(py)));
      if (type === 'down') { down = true; latch = [x, y]; }
      else if (type === 'up') down = false;
      else if (type === 'cancel') { down = false; latch = null; }
    },
    back() { if (on) { tryit.back(); note = ''; emit(); } },
    restart() { if (on) { tryit.restart(); note = ''; fired = 'off'; dismissAt = null; emit(); } },
    // The fire-alert control: off | low | med | high puts that alert into the sample scene (the screen must be Scan to show it).
    // A video alert block (timing) plays in, holds HOLD_MS, then is dismissed so its out plays.
    alert(name) {
      const level = LEVELS[name];
      if (!on || level === undefined) return false;
      if (!tryit.alert(level, now())) return false;
      fired = name; lastDraw = -Infinity; dismissAt = null;
      if (level >= 0) {
        const t = timing ? timing(level) : null;
        lastFired = name; replayable = !!t;
        if (t) { dismissAt = now() + t.inMs + HOLD_MS; outMs = t.outMs; }
      }
      emit();
      return true;
    },
    // Replay in / out: fire the last fired level again (a new alert: its in, hold and out). False when there is none to replay.
    replay() { return on && replayable && lastFired !== null ? this.alert(lastFired) : false; },
    running: () => on,
  };
}
