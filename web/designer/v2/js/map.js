// Designer 2.0: the navigation map. layoutMap is pure (tested without a browser); drawMap builds the SVG.
// The loader decides which taps open which screen (bridge nav()); nothing here knows what a tap does.
const BOX_W = 112, BOX_H = 36, PITCH_X = 160, PITCH_Y = 52, ORIGIN = 8, LABEL_MAX = 24, PAIR_GAP = 7;
const NS = 'http://www.w3.org/2000/svg';

export function layoutMap(screens, nav, start, labelOf) {
  const n = screens.length, edges = (nav && nav.edges) || [], reach = (nav && nav.reachable) || [];
  const dist = new Array(n).fill(-1);
  if (start >= 0 && start < n) {
    dist[start] = 0;
    const q = [start];
    for (let h = 0; h < q.length; h++) {
      for (const e of edges) if (e.from === q[h] && e.to >= 0 && e.to < n && dist[e.to] < 0) { dist[e.to] = dist[q[h]] + 1; q.push(e.to); }
    }
  }
  const red = screens.map((_, i) => dist[i] < 0 || reach[i] === false);
  const last = Math.max(-1, ...dist.filter((d, i) => !red[i]));
  const rows = new Map();
  const boxes = screens.map((s, i) => {
    const col = red[i] ? last + 1 : dist[i], row = rows.get(col) || 0;
    rows.set(col, row + 1);
    return { i, id: s.id, col, row, x: ORIGIN + col * PITCH_X, y: ORIGIN + row * PITCH_Y, w: BOX_W, h: BOX_H, red: red[i], start: i === start };
  });
  const arrows = [], at = new Map();
  for (const e of edges) {
    if (e.from === e.to || e.from < 0 || e.from >= n || e.to < 0 || e.to >= n) continue;
    const key = e.from + ':' + e.to;
    let a = at.get(key);
    if (!a) { a = { from: e.from, to: e.to, labels: [], hold: true, blocks: [] }; at.set(key, a); arrows.push(a); }
    a.blocks.push({ block: e.block, hold: e.hold });
  }
  for (const a of arrows) {
    a.blocks.sort((p, q) => p.block - q.block);
    a.labels = a.blocks.map((b) => labelOf(a.from, b.block));
    a.hold = a.blocks.every((b) => b.hold);
    delete a.blocks;
  }
  const has = new Set(arrows.map((a) => a.from + ':' + a.to));
  for (const a of arrows) Object.assign(a, arrowGeometry(boxes[a.from], boxes[a.to], has.has(a.to + ':' + a.from)));
  return { boxes, arrows };
}

// Where one arrow and its label go. A pair (A->B and B->A) is drawn apart: the arrow from the lower-numbered screen
// sits PAIR_GAP to one side of the centre line, the return PAIR_GAP to the other, and the labels go on the outer sides.
function arrowGeometry(f, t, paired) {
  const right = t.x > f.x, left = t.x < f.x, horiz = right || left;
  const side = paired ? (f.i < t.i ? -1 : 1) : 0, o = side * PAIR_GAP;
  let x1 = right ? f.x + f.w : left ? f.x : f.x + f.w / 2, y1 = horiz ? f.y + f.h / 2 : t.y > f.y ? f.y + f.h : f.y;
  let x2 = right ? t.x : left ? t.x + t.w : t.x + t.w / 2, y2 = horiz ? t.y + t.h / 2 : t.y > f.y ? t.y : t.y + t.h;
  if (horiz) { y1 += o; y2 += o; } else { x1 += o; x2 += o; }
  const mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
  const label = horiz ? { x: mx, y: side > 0 ? my + 11 : my - 3, anchor: 'middle' } : { x: mx + (side >= 0 ? 4 : -4), y: my, anchor: side >= 0 ? 'start' : 'end' };
  return { line: { x1, y1, x2, y2 }, label };
}

const clip = (s, n) => (s.length > n ? s.slice(0, n - 1) + '…' : s);

// Build the SVG into `svg` (emptied first). onPick(i) is called when a box is clicked or activated by keyboard.
export function drawMap(svg, map, onPick) {
  while (svg.firstChild) svg.removeChild(svg.firstChild);
  const mk = (tag, attrs, text) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); if (text !== undefined) e.textContent = text; return e; };
  const w = Math.max(0, ...map.boxes.map((b) => b.x + b.w)) + ORIGIN, h = Math.max(0, ...map.boxes.map((b) => b.y + b.h)) + ORIGIN;
  svg.setAttribute('width', w); svg.setAttribute('height', h); svg.setAttribute('viewBox', `0 0 ${w} ${h}`);
  const defs = mk('defs', {}), m = mk('marker', { id: 'maparrow', markerWidth: 8, markerHeight: 8, refX: 7, refY: 4, orient: 'auto' });
  m.append(mk('path', { d: 'M0,0 L8,4 L0,8 z', class: 'maphead' })); defs.append(m); svg.append(defs);
  for (const a of map.arrows) {
    const { x1, y1, x2, y2 } = a.line;
    svg.append(mk('line', { x1, y1, x2, y2, class: 'mapline' + (a.hold ? ' hold' : ''), 'marker-end': 'url(#maparrow)' }));
    const label = clip(a.labels.filter((s) => s).join(', '), LABEL_MAX);
    if (label) svg.append(mk('text', { x: a.label.x, y: a.label.y, class: 'maplabel', 'text-anchor': a.label.anchor }, label));
  }
  for (const b of map.boxes) {
    const g = mk('g', { class: 'mapbox' + (b.red ? ' red' : '') + (b.start ? ' start' : ''), tabindex: 0, role: 'button', 'data-i': b.i });
    g.append(mk('rect', { x: b.x, y: b.y, width: b.w, height: b.h, rx: 6 }));
    g.append(mk('text', { x: b.x + b.w / 2, y: b.y + (b.red ? 15 : 22), 'text-anchor': 'middle' }, (b.start ? '▶ ' : '') + b.id));
    if (b.red) g.append(mk('text', { x: b.x + b.w / 2, y: b.y + 29, 'text-anchor': 'middle', class: 'mapsub' }, '(unreachable)'));
    g.addEventListener('click', () => onPick(b.i));
    g.addEventListener('keydown', (ev) => { if (ev.key === 'Enter' || ev.key === ' ') { ev.preventDefault(); onPick(b.i); } });
    svg.append(g);
  }
}
