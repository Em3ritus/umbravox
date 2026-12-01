// Designer 2.0: Try it. Feeds pointer samples to the device's touch loop (v2.tryit) once per animation frame and paints
// what the device draws. Everything the browser supplies (raf, clock, document) is injected so node tests can drive it.
export function createTryIt({ tryit, draw, onState, raf, caf, now, doc }) {
  let on = false, id = 0, down = false, x = 0, y = 0, note = '', last = '';
  const emit = () => {
    const s = { screenId: on ? tryit.screen() : -1, note, ring: on && tryit.ring(), running: on, canBack: on && tryit.canBack() };
    const k = JSON.stringify(s);
    if (k !== last) { last = k; onState(s); }
  };
  const tick = () => {
    if (!on) return;
    const r = tryit.step(now(), down, x, y);
    if (r === 'device') note = tryit.note(); else if (r === 'moved') note = '';
    const f = tryit.frame();
    if (f) draw(f);
    emit();
    if (on) id = raf(tick);
  };
  const hide = () => { if (doc.visibilityState === 'hidden') stop(); };
  function start(palette) {
    stop();
    if (!tryit.begin(palette)) return false;
    on = true; down = false; note = ''; last = '';
    doc.addEventListener('visibilitychange', hide);
    const f = tryit.frame(); if (f) draw(f);
    emit();
    id = raf(tick);
    return true;
  }
  function stop() {
    if (!on) return;
    on = false; caf(id); doc.removeEventListener('visibilitychange', hide);
    tryit.end(); note = ''; down = false;
    emit();
  }
  return {
    start, stop,
    pointer(type, px, py) {
      if (!on) return;
      x = px; y = py;
      if (type === 'down') down = true; else if (type === 'up' || type === 'cancel') down = false;
    },
    back() { if (on) { tryit.back(); note = ''; emit(); } },
    restart() { if (on) { tryit.restart(); note = ''; emit(); } },
    running: () => on,
  };
}
