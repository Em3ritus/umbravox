// Designer 2.0: the editor page. The theme is untrusted: everything from it goes in with textContent.
import { createV2, problemLine } from './bridge.js';
import { themeFiles, readZip, readSelected, fetchBuiltin, CAP } from './files.js';
import { createEditor } from './editor.js';
import { attach, downloadGate } from './canvas.js';

const $ = (id) => document.getElementById(id);
const LABEL = { green: 'fast enough', amber: 'near the limit', red: 'too slow' };
let v2 = null, theme = null, sel = 0, ed = null, overlay = null;

const verdict = (text, cls) => { const e = $('verdict'); e.textContent = text; e.className = 'verdict ' + (cls || ''); };
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
const heading = (text) => { $('themehead').textContent = text || ''; };
const palette = () => +$('palette').value || 0;

function showIgnored(list) {
  $('ignored').textContent = list.length ? `Ignored (not part of a theme): ${list.join(', ')}` : '';
}

function drawFrame() {                               // the picture only (cheap enough for every drag step)
  const img = v2.render(sel, palette());
  const g = $('view').getContext('2d');
  if (img) g.putImageData(img, 0, 0); else g.clearRect(0, 0, 480, 320);
}

function drawSelected() {
  const pal = palette(), s = theme.screens[sel];
  $('shown').textContent = s.id;
  drawFrame();
  const m = v2.meter(sel, pal);
  const set = (id, v) => { $(id).textContent = v === undefined ? '' : String(v); };
  set('m-entry', m && m.entry); set('m-slow', m && m.slow); set('m-bentry', m && m.budgetEntry); set('m-bslow', m && m.budgetSlow);
  $('m-status').textContent = m ? `${m.status}: ${LABEL[m.status]}` : 'No meter for this screen.';
  for (const b of $('screens').querySelectorAll('button')) b.setAttribute('aria-current', String(+b.dataset.i === sel));
  if (overlay) overlay.render();
  buildBlocks();
}

function buildList() {
  const ul = $('screens'); ul.replaceChildren();
  theme.screens.forEach((s, i) => {
    const m = v2.meter(i, palette());
    const b = el('button'); b.type = 'button'; b.dataset.i = i;
    b.append(el('span', 'dot ' + (m ? m.status : '')), el('span', 'id', s.id));
    b.append(el('span', 'eng', s.engine >= 0 ? 'engine' : 'plain'));
    if (m) b.append(el('span', 'lbl ' + m.status, m.status));
    if (i === theme.start) b.append(el('span', 'start', 'start'));
    b.title = m ? `meter: ${m.status} (${LABEL[m.status]})` : '';
    b.addEventListener('click', () => { sel = i; if (overlay) overlay.select(null); drawSelected(); });
    const li = el('li'); li.append(b); ul.append(li);
  });
}

function buildBlocks() {                             // the selected screen's blocks by name, in draw order (later = on top)
  const ul = $('blocklist'); ul.replaceChildren();
  if (!ed || !overlay) return;
  const cur = overlay.selected(), bl = ed.blocks(sel);
  bl.forEach((b, k) => {
    const btn = el('button'); btn.type = 'button';
    btn.setAttribute('aria-current', String(!!cur && cur.k === k));
    btn.append(el('span', 'id' + (b.group >= 0 ? ' child' : ''), b.label));
    if (b.locked) btn.append(el('span', 'eng', 'set'));
    btn.title = b.locked ? `${b.label}: from a set, edit it in the set` : b.label;
    btn.addEventListener('click', () => overlay.select(k));
    const li = el('li', b.locked ? 'locked' : ''); li.append(btn); ul.append(li);
  });
}

function showProblems(r) {                           // every line from the theme goes in with textContent
  const ul = $('problems'); ul.replaceChildren();
  if (!r || r.ok) { $('problemhead').hidden = true; ul.hidden = true; $('problemmore').hidden = true; return; }
  $('problemhead').hidden = false; ul.hidden = false;
  $('problemhead').textContent = `${r.problems.length}${r.more ? '+' : ''} problem${r.problems.length === 1 ? '' : 's'}`;
  for (const p of r.problems) ul.append(el('li', '', problemLine(p)));
  $('problemmore').hidden = !r.more;
}

function report(r) {                                 // the loader's verdict, as text
  showProblems(r);
  if (!r.ok) {
    verdict(`Refused: ${r.why}`, 'bad');
    heading(`Draft: ${r.name}${r.author ? ' by ' + r.author : ''} (not accepted)`);
  } else {
    verdict(`Accepted: ${r.name} by ${r.author}, ${r.screens.length} screens.`, 'ok');
    heading(`Theme: ${r.name}${r.author ? ' by ' + r.author : ''}`);
  }
}

function statuses() { return theme.screens.map((_, i) => { const m = v2.meter(i, palette()); return m ? m.status : ''; }); }

function updateTools() {
  if (!ed) return;
  const s = overlay && overlay.selected(), can = !!s && !s.locked;
  $('undo').disabled = !ed.canUndo; $('redo').disabled = !ed.canRedo;
  for (const id of ['forward', 'back', 'dup', 'del']) $(id).disabled = !can;
  const g = downloadGate(ed.result, statuses());
  $('download').disabled = !g.ok; $('dlnote').textContent = g.why;
  buildBlocks();
}

function refresh() {                                 // after an edit: everything that depends on the theme
  theme = ed.result;
  if (sel >= theme.screens.length) sel = Math.max(0, theme.start);
  report(theme); buildList(); drawSelected(); updateTools();
}

const hooks = {
  screen: () => sel,
  frame: () => drawFrame(),
  refresh: () => refresh(),
  status: (t) => { $('editstatus').textContent = t; },
  changed: () => updateTools(),
};

function stopEditing() {
  if (overlay) { overlay.destroy(); overlay = null; }
  ed = null; $('editstatus').textContent = '';
}

function show(entries, extraIgnored) {
  const { files, ignored } = themeFiles(entries);
  showIgnored([...extraIgnored, ...ignored]);
  stopEditing();
  const e = createEditor(files, v2);                // the loader decides; the page only reports
  const r = e.result;
  heading('');
  showProblems(r);
  if (!r.drawable) {
    verdict(`Refused: ${r.why}`, 'bad');
    theme = null; $('stage').hidden = true; return;
  }
  ed = e; theme = r; sel = Math.max(0, r.start);     // refused but drawable: look at it and fix it; nothing is enabled by this
  $('stage').hidden = false;
  overlay = attach($('host'), $('view'), ed, hooks);
  report(r); buildList(); drawSelected(); updateTools();
}

let gen = 0;                                         // load counter: a slower earlier load never overwrites a newer one
async function guard(fn) {
  const mine = ++gen;
  showIgnored([]); heading(''); showProblems(null);
  try { await fn(() => mine === gen); } catch (e) {
    if (mine !== gen) return;
    stopEditing(); theme = null; $('stage').hidden = true; heading(''); showProblems(null); verdict(`Could not read it: ${e.message}`, 'bad');
  }
}

async function fromFolder(list, current) {
  const byPath = new Map(list.map((f) => [f.webkitRelativePath || f.name, f]));
  const { entries, ignored } = await readSelected([...byPath.keys()], async (p) => {
    const f = byPath.get(p);                         // only theme files get here; each read is capped
    return { bytes: new Uint8Array(await f.slice(0, CAP).arrayBuffer()), size: f.size };
  });
  if (current()) show(entries, ignored);
}

async function fromZip(file, current) {
  const { entries, ignored } = await readZip(new Uint8Array(await file.arrayBuffer()));
  if (current()) show(entries, ignored);
}

function download() {
  if (!ed || !downloadGate(ed.result, statuses()).ok) return;
  const name = (theme.name || 'theme').replace(/[^A-Za-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'theme';
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([ed.toZip()], { type: 'application/zip' }));
  a.download = `${name}.zip`;
  document.body.append(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

async function boot() {
  const factory = (await import(new URL('../../wasm/uv_preview.js', import.meta.url).href)).default;
  v2 = createV2(await factory());
  const sel_ = $('palette');
  v2.palettes().forEach((n, i) => { const o = el('option', '', n); o.value = i; sel_.append(o); });
  sel_.addEventListener('change', () => { if (theme) { buildList(); drawSelected(); updateTools(); } });
  $('builtin').addEventListener('click', () => guard(async (current) => { const m = await fetchBuiltin(new URL('../builtin/', import.meta.url).href); if (current()) show(m, []); }));
  $('folder').addEventListener('change', (e) => { const l = [...e.target.files]; e.target.value = ''; guard((c) => fromFolder(l, c)); });
  $('zip').addEventListener('change', (e) => { const f = e.target.files[0]; e.target.value = ''; if (f) guard((c) => fromZip(f, c)); });
  $('undo').addEventListener('click', () => { if (ed && ed.undo()) { overlay.select(null); refresh(); $('editstatus').textContent = ''; } });
  $('redo').addEventListener('click', () => { if (ed && ed.redo()) { overlay.select(null); refresh(); $('editstatus').textContent = ''; } });
  for (const [id, act] of [['forward', 'forward'], ['back', 'back'], ['dup', 'dup'], ['del', 'del']]) $(id).addEventListener('click', () => overlay && overlay.act(act));
  $('download').addEventListener('click', download);
  verdict('Choose a theme above.');
}

boot().catch((e) => verdict(`The preview engine did not start: ${e.message}`, 'bad'));
