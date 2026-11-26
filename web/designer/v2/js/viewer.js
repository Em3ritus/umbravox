// Designer 2.0 stage (a): the read-only viewer page. The theme is untrusted: everything from it goes in with textContent.
import { createV2, problemLine } from './bridge.js';
import { themeFiles, readZip, readSelected, fetchBuiltin, CAP } from './files.js';

const $ = (id) => document.getElementById(id);
const LABEL = { green: 'fast enough', amber: 'near the limit', red: 'too slow' };
let v2 = null, theme = null, sel = 0;

const verdict = (text, cls) => { const e = $('verdict'); e.textContent = text; e.className = 'verdict ' + (cls || ''); };
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
const heading = (text) => { $('themehead').textContent = text || ''; };
const palette = () => +$('palette').value || 0;

function showIgnored(list) {
  $('ignored').textContent = list.length ? `Ignored (not part of a theme): ${list.join(', ')}` : '';
}

function drawSelected() {
  const pal = palette(), s = theme.screens[sel];
  $('shown').textContent = s.id;
  const img = v2.render(sel, pal);
  const g = $('view').getContext('2d');
  if (img) g.putImageData(img, 0, 0); else g.clearRect(0, 0, 480, 320);
  const m = v2.meter(sel, pal);
  const set = (id, v) => { $(id).textContent = v === undefined ? '' : String(v); };
  set('m-entry', m && m.entry); set('m-slow', m && m.slow); set('m-bentry', m && m.budgetEntry); set('m-bslow', m && m.budgetSlow);
  $('m-status').textContent = m ? `${m.status}: ${LABEL[m.status]}` : 'No meter for this screen.';
  for (const b of $('screens').querySelectorAll('button')) b.setAttribute('aria-current', String(+b.dataset.i === sel));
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
    b.addEventListener('click', () => { sel = i; drawSelected(); });
    const li = el('li'); li.append(b); ul.append(li);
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

function show(entries, extraIgnored) {
  const { files, ignored } = themeFiles(entries);
  showIgnored([...extraIgnored, ...ignored]);
  const r = v2.load(files);                       // the loader decides; the page only reports
  heading('');
  showProblems(r);
  if (!r.ok) {
    verdict(`Refused: ${r.why}`, 'bad');
    if (!r.drawable) { theme = null; $('stage').hidden = true; return; }
    theme = r; sel = Math.max(0, r.start);           // refused but drawable: look at it; nothing is enabled by this
    heading(`Draft: ${r.name}${r.author ? ' by ' + r.author : ''} (not accepted)`);
    $('stage').hidden = false; buildList(); drawSelected();
    return;
  }
  theme = r; sel = Math.max(0, r.start);
  verdict(`Accepted: ${r.name} by ${r.author}, ${r.screens.length} screens.`, 'ok');
  heading(`Theme: ${r.name}${r.author ? ' by ' + r.author : ''}`);
  $('stage').hidden = false;
  buildList(); drawSelected();
}

let gen = 0;                                         // load counter: a slower earlier load never overwrites a newer one
async function guard(fn) {
  const mine = ++gen;
  showIgnored([]); heading(''); showProblems(null);
  try { await fn(() => mine === gen); } catch (e) {
    if (mine !== gen) return;
    theme = null; $('stage').hidden = true; heading(''); showProblems(null); verdict(`Could not read it: ${e.message}`, 'bad');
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

async function boot() {
  const factory = (await import(new URL('../../wasm/uv_preview.js', import.meta.url).href)).default;
  v2 = createV2(await factory());
  const sel_ = $('palette');
  v2.palettes().forEach((n, i) => { const o = el('option', '', n); o.value = i; sel_.append(o); });
  sel_.addEventListener('change', () => { if (theme) { buildList(); drawSelected(); } });
  $('builtin').addEventListener('click', () => guard(async (current) => { const m = await fetchBuiltin(new URL('../builtin/', import.meta.url).href); if (current()) show(m, []); }));
  $('folder').addEventListener('change', (e) => { const l = [...e.target.files]; e.target.value = ''; guard((c) => fromFolder(l, c)); });
  $('zip').addEventListener('change', (e) => { const f = e.target.files[0]; e.target.value = ''; if (f) guard((c) => fromZip(f, c)); });
  verdict('Choose a theme above.');
}

boot().catch((e) => verdict(`The preview engine did not start: ${e.message}`, 'bad'));
