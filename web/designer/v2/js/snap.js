// Designer 2.0 stage (b2a): the drag arithmetic of the canvas editor. Pure numbers in logical (480x320) pixels. It only
// proposes a rect; whether the device accepts it is the loader's call.
const MIN = 4;                                         // a resize never makes a side smaller than this

const lines = (others, axis) => others.flatMap(([x, y, w, h]) => {
  const a = axis === 0 ? x : y, n = axis === 0 ? w : h;
  return [a, a + n / 2, a + n];
});

// The nearest neighbour line to any of `vals` within `near`: {shift, guide}, or null.
function nearest(vals, ls, near) {
  let best = null;
  for (const v of vals) for (const l of ls) {
    const d = l - v;
    if (Math.abs(d) <= near && (!best || Math.abs(d) < Math.abs(best.shift))) best = { shift: d, guide: l };
  }
  return best;
}

// start: [x, y, w, h]; mode: 'move' or the edges being dragged ('n','s','e','w','ne','nw','se','sw'); dx, dy: the pointer's
// travel since the drag began; others: the rects of the other blocks on the screen.
export function dragRect(start, mode, dx, dy, others, opts = {}) {
  const grid = opts.grid || 4, near = opts.near || 4;
  const guides = { x: [], y: [] };
  const [sx, sy, sw, sh] = start;
  const snapEdge = (v, axis) => {
    const n = nearest([v], lines(others, axis), near);
    if (n) { (axis === 0 ? guides.x : guides.y).push(n.guide); return v + n.shift; }
    return Math.round(v / grid) * grid;
  };
  if (mode === 'move') {
    const out = [];
    for (const axis of [0, 1]) {
      const a = (axis === 0 ? sx + dx : sy + dy), n = axis === 0 ? sw : sh;
      const hit = nearest([a, a + n / 2, a + n], lines(others, axis), near);
      if (hit) { (axis === 0 ? guides.x : guides.y).push(hit.guide); out.push(Math.round(a + hit.shift)); }
      else out.push(Math.round(a / grid) * grid);
    }
    return { rect: [out[0], out[1], sw, sh], guides };
  }
  let l = sx, t = sy, r = sx + sw, b = sy + sh;
  if (mode.includes('w')) l = Math.round(snapEdge(sx + dx, 0));
  if (mode.includes('e')) r = Math.round(snapEdge(sx + sw + dx, 0));
  if (mode.includes('n')) t = Math.round(snapEdge(sy + dy, 1));
  if (mode.includes('s')) b = Math.round(snapEdge(sy + sh + dy, 1));
  if (mode.includes('w') && l > r - MIN) l = r - MIN;
  if (mode.includes('e') && r < l + MIN) r = l + MIN;
  if (mode.includes('n') && t > b - MIN) t = b - MIN;
  if (mode.includes('s') && b < t + MIN) b = t + MIN;
  return { rect: [l, t, r - l, b - t], guides };
}

// A pointer position on the page to a pixel of the 480x320 screen drawn in `box` (a getBoundingClientRect-like object).
export function clientToLogical(clientX, clientY, box) {
  return [Math.round(((clientX - box.left) * 480) / box.width), Math.round(((clientY - box.top) * 320) / box.height)];
}

export function nudge(rect, dx, dy) {
  return [rect[0] + dx, rect[1] + dy, rect[2], rect[3]];
}
