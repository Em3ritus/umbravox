// Designer 2.0 stage (b2a): the canvas overlay. The device's code paints the screen; one page element per block sits on top
// (positioned in percent of the 480x320 picture, so it follows any size the canvas is shown at). Text from the theme is
// never put in the page except through textContent.
import { renameWarning } from '../../js/share.js';
import { dragRect, clientToLogical, nudge } from './snap.js';

const HANDLES = ['nw', 'n', 'ne', 'e', 'se', 's', 'sw', 'w'];
const W = 480, H = 320;

// What the overlay draws: one box per block, in block order (later = on top).
export function overlayModel(blocks, selected, shown = []) {
  return blocks.map((b, i) => ({
    i, rect: [b.x, b.y, b.w, b.h], locked: !!b.locked, set: typeof b.set === 'string' ? b.set : null, why: b.lockReason || '', selected: i === selected, hidden: shown[i] === false,
    handles: i === selected && !b.locked, label: b.label || `block ${i + 1}`,
  }));
}

// The block to select after an edit that moved or copied an item by d places: the block now at item (or child) + d, or the
// current one when there is none (a move past either end changes nothing).
export function nextSelection(blocks, b, d, current) {
  const a = b.setAt;
  // A set copy: the screen's item/child are the include's, so look in the set's own order (same include item, same set).
  if (a) {
    const k = blocks.findIndex((c) => c.setAt && c.item === b.item && c.set === b.set
      && (a.child >= 0 ? c.setAt.item === a.item && c.setAt.child === a.child + d : c.setAt.item === a.item + d && c.setAt.child === -1));
    return k >= 0 ? k : current;
  }
  const k = blocks.findIndex((c) => (b.child >= 0
    ? c.item === b.item && c.child === b.child + d && c.group === b.group
    : c.item === b.item + d && c.child === b.child));
  return k >= 0 ? k : current;
}

// Whether "Download zip" is on: the device's loader accepts the theme and the meter calls no screen too slow.
export function downloadGate(result, statuses) {
  if (!result.ok) return { ok: false, why: 'The device would refuse this theme. Fix the problems listed first.' };
  if (statuses.includes('red')) return { ok: false, why: 'A screen is too slow for the device (see the meter).' };
  return { ok: true, why: '' };
}

// Whether "Share" is on (the same gate as Download) and what to say about a name the gallery already has.
export function v2ShareState(gate, name, galleryName) {
  return { enabled: !!gate.ok, warn: renameWarning(name, galleryName) };
}

// The editor's block calls over one list's row template: its cells as blocks (item = the cell's place, so nextSelection works),
// so attach() drags, nudges, reorders and deletes cells with the code it uses for blocks. The screen argument is ignored.
export function rowAdapter(ed, screen, k) {
  const row = () => ed.rowOf(screen, k);
  return {
    blocks: () => { const r = row(); return r.err ? [] : r.cells.map((c) => ({ x: c.rect[0], y: c.rect[1], w: c.rect[2], h: c.rect[3], label: c.label, group: -1, locked: false, item: c.c, child: -1 })); },
    setRect: (_, c, rect) => ed.setCellRect(screen, k, c, rect),
    move: (_, c, d) => ed.moveCell(screen, k, c, d),
    remove: (_, c) => ed.removeCell(screen, k, c),
    duplicate: (_, c) => ed.duplicateCell(screen, k, c),
    beginDrag: () => ed.beginDrag(), endDrag: () => ed.endDrag(), abortDrag: () => ed.abortDrag(),
  };
}

// hooks: screen() the shown screen's index; size() optional {w, h} of the picture (default 480x320); frame() redraw the picture only; refresh() redraw everything (lists, meter,
// problems); status(text); changed() the selection or the edit state changed.
export function attach(host, canvas, ed, hooks) {
  const overlay = host.querySelector('.v2overlay');
  const ctl = new AbortController(), on = (t, ev, fn) => t.addEventListener(ev, fn, { signal: ctl.signal });
  let sel = null, drag = null;

  const size = () => (hooks.size ? hooks.size() : { w: W, h: H });
  const pct = (v, n) => `${(v / n) * 100}%`;
  const blocks = () => ed.blocks(hooks.screen());
  const mk = (cls) => { const e = document.createElement('div'); e.className = cls; return e; };

  function render(guides) {
    overlay.replaceChildren();
    const bl = blocks();
    if (sel !== null && !bl[sel]) sel = null;
    for (const m of overlayModel(bl, sel, hooks.shown ? hooks.shown() : [])) {
      const e = mk('box' + (m.selected ? ' sel' : '') + (m.set ? ' fromset' : '') + (m.locked ? ' locked' : '') + (m.hidden ? ' hidden' : ''));
      const z = size();
      e.style.left = pct(m.rect[0], z.w); e.style.top = pct(m.rect[1], z.h);
      e.style.width = pct(m.rect[2], z.w); e.style.height = pct(m.rect[3], z.h);
      e.tabIndex = 0; e.dataset.i = m.i;
      e.setAttribute('role', 'button');
      const why = m.why || 'this block cannot be edited here';
      e.setAttribute('aria-label', m.locked ? `${m.label}, locked: ${why}` : m.label);
      e.title = m.locked ? `${m.label} (${why})` : m.label;
      const tag = mk('tag'); tag.textContent = m.label; e.append(tag);
      if (m.handles) for (const h of HANDLES) { const d = mk('handle ' + h); d.dataset.h = h; e.append(d); }
      overlay.append(e);
    }
    for (const x of (guides && guides.x) || []) { const g = mk('guide gx'); g.style.left = pct(x, size().w); overlay.append(g); }
    for (const y of (guides && guides.y) || []) { const g = mk('guide gy'); g.style.top = pct(y, size().h); overlay.append(g); }
  }

  function select(k) {
    sel = k;
    render();
    if (k !== null) { const e = overlay.querySelector(`.box[data-i="${k}"]`); if (e) e.focus({ preventScroll: true }); }
    hooks.changed();
  }

  const point = (e) => clientToLogical(e.clientX, e.clientY, canvas.getBoundingClientRect());

  on(overlay, 'pointerdown', (e) => {
    if (!e.isPrimary || e.button !== 0 || drag) return;     // only the first finger / left button starts or owns a drag
    if (hooks.beforeSelect) hooks.beforeSelect();           // typed-but-uncommitted panel text goes to its own block first
    const box = e.target.closest && e.target.closest('.box');
    if (!box) { select(null); return; }
    const k = +box.dataset.i, b = blocks()[k];
    if (sel !== k) select(k);
    if (!b || b.locked) { hooks.status(b && b.locked ? `This block is locked: ${b.lockReason || 'it cannot be edited here'}.` : ''); return; }
    const h = e.target.dataset && e.target.dataset.h;
    drag = { k, mode: h || 'move', start: [b.x, b.y, b.w, b.h], pt: point(e) };
    ed.beginDrag();
    overlay.setPointerCapture(e.pointerId);
    e.preventDefault();
  });

  on(overlay, 'pointermove', (e) => {
    if (!drag) return;
    const p = point(e), bl = blocks();
    const others = bl.filter((_, i) => i !== drag.k).map((b) => [b.x, b.y, b.w, b.h]);
    const r = dragRect(drag.start, drag.mode, p[0] - drag.pt[0], p[1] - drag.pt[1], others);
    const res = ed.setRect(hooks.screen(), drag.k, r.rect);
    hooks.status(res.ok ? '' : res.reason);
    hooks.frame();
    render(r.guides);
  });

  function finish(abort) {
    if (!drag) return;
    drag = null;
    if (abort) ed.abortDrag(); else ed.endDrag();
    hooks.refresh();
  }
  on(overlay, 'pointerup', () => finish(false));
  on(overlay, 'pointercancel', () => finish(true));
  on(overlay, 'lostpointercapture', () => finish(true));    // after pointerup this is a no-op (drag already null)

  function act(name) {
    if (sel === null) return;
    const b = blocks()[sel], s = hooks.screen();
    if (!b) return;
    let r, next = sel;
    if (name === 'del') { r = ed.remove(s, sel); next = null; }
    else if (name === 'forward') { r = ed.move(s, sel, 1); if (r.ok) next = nextSelection(blocks(), b, 1, sel); }
    else if (name === 'back') { r = ed.move(s, sel, -1); if (r.ok) next = nextSelection(blocks(), b, -1, sel); }
    else if (name === 'dup') { r = ed.duplicate(s, sel); if (r.ok) next = nextSelection(blocks(), b, 1, sel); }
    else return;
    hooks.status(r.ok ? '' : r.reason);
    if (r.ok && r.changed) { sel = next; hooks.refresh(); select(next); }
  }

  // render() rebuilds the boxes on every drag step, so focus leaves them: Escape must be heard on the document.
  on(document, 'keydown', (e) => { if (drag && e.key === 'Escape') { finish(true); e.preventDefault(); } });

  on(overlay, 'keydown', (e) => {
    if (e.key === 'Escape') { if (!drag) select(null); e.preventDefault(); return; }
    const box = e.target.closest && e.target.closest('.box');
    if (!box) return;
    const k = +box.dataset.i;
    if (sel !== k) { sel = k; render(); }
    const b = blocks()[k];
    const arrows = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
    if (arrows) {
      e.preventDefault();
      if (!b || b.locked) { hooks.status(`This block is locked: ${b && b.lockReason || 'it cannot be edited here'}.`); return; }
      const step = e.shiftKey ? 4 : 1;
      const r = ed.setRect(hooks.screen(), k, nudge([b.x, b.y, b.w, b.h], arrows[0] * step, arrows[1] * step));
      hooks.status(r.ok ? '' : r.reason);
      hooks.refresh(); select(k);
    } else if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); act('del'); }
    else if (e.key === 'PageUp') { e.preventDefault(); act('forward'); }
    else if (e.key === 'PageDown') { e.preventDefault(); act('back'); }
  });
  on(overlay, 'focusin', (e) => {
    const box = e.target.closest && e.target.closest('.box');
    if (box && sel !== +box.dataset.i) { sel = +box.dataset.i; render(); const f = overlay.querySelector(`.box[data-i="${sel}"]`); if (f) f.focus({ preventScroll: true }); hooks.changed(); }
  });

  render();
  return {
    render: () => render(),
    select,
    act,
    selected: () => { const b = sel === null ? null : blocks()[sel]; return b ? { k: sel, locked: !!b.locked, set: typeof b.set === 'string' ? b.set : null } : null; },
    destroy: () => { ctl.abort(); overlay.replaceChildren(); },
  };
}
