// Designer 2.0: Try it. Feeds pointer samples to the device's touch loop (v2.tryit) once per animation frame and paints
// what the device draws. Everything the browser supplies (raf, clock, document) is injected so node tests can drive it.
const LEVELS = { off: -1, low: 0, med: 1, high: 2 };
export function createTryIt({ tryit, draw, onState, raf, caf, now, doc }) {
  let on = false, fired = 'off', id = 0, down = false, x = 0, y = 0, note = '', last = '';
  let latch = null, wasDown = false, lastRing = false, lastDraw = -Infinity;   // latch: a press that came and went inside one frame
  const IDLE_MS = 100;                       // nothing happening: repaint at 10 Hz (the radar still moves), not at the display rate
  const emit = () => {
    const s = { screenId: on ? tryit.screen() : -1, note, ring: on && tryit.ring(), running: on, alert: on ? fired : 'off', canBack: on && tryit.canBack() };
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
    if (fired !== 'off' && !tryit.alertOn()) { fired = 'off'; note = ''; }   // a tap dismissed the alert (the board's alert gate)
    const ring = tryit.ring();
    if (r !== 'none' || down || wasDown || ring || lastRing || t - lastDraw >= IDLE_MS) {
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
    doc.addEventListener('visibilitychange', hide);
    const f = tryit.frame(); if (f) draw(f);
    emit();
    id = raf(tick);
    return true;
  }
  function stop() {
    if (!on) return;
    on = false; caf(id); doc.removeEventListener('visibilitychange', hide);
    tryit.end(); fired = 'off'; note = ''; down = false; latch = null;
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
    restart() { if (on) { tryit.restart(); note = ''; fired = 'off'; emit(); } },
    // The fire-alert control: off | low | med | high puts that alert into the sample scene (the screen must be Scan to show it).
    alert(name) {
      const level = LEVELS[name];
      if (!on || level === undefined) return false;
      if (!tryit.alert(level, now())) return false;
      fired = name; lastDraw = -Infinity; emit();
      return true;
    },
    running: () => on,
  };
}
