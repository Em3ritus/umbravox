// Designer 2.0 (b2b): the property panel. The first half is pure (node-tested): parse a typed field, format a value,
// list a block's fields. The second half (createPanel) is thin DOM. The loader still judges every value; the panel only
// turns text into a JSON value. Theme text goes into the page with textContent / .value only, never innerHTML.
import { PROPS, CELL_PROPS, suggestions } from './props.js';

const STRUCTURAL = new Set(['type', 'rect']);        // never fields (the type is fixed, the rect moves on the canvas)

// Typed text -> {value} (undefined = remove the key) or {error}.
export function parseField(entry, str) {
  const s = entry.kind === 'text' ? String(str) : String(str).trim();   // text keeps its spaces (a template " {}")
  if (s.trim() === '') return { value: undefined };
  switch (entry.kind) {
    case 'int': {
      if (!/^-?\d+$/.test(s)) return { error: 'a whole number' + range(entry) };
      const n = Number(s);
      if ((entry.min !== undefined && n < entry.min) || (entry.max !== undefined && n > entry.max)) return { error: 'a whole number' + range(entry) };
      return { value: n };
    }
    case 'enum':
      return (entry.values || []).includes(s) ? { value: entry.bool ? s === 'true' : s } : { error: `one of: ${(entry.values || []).join(', ')}` };
    case 'json':
      try { return { value: JSON.parse(s) }; } catch (e) { return { error: `not valid JSON: ${e.message}` }; }
    default:                                          // colour, text, art, font, source
      return { value: s };
  }
}
const range = (e) => (e.min !== undefined && e.max !== undefined ? `, ${e.min} to ${e.max}` : e.min !== undefined ? `, at least ${e.min}` : e.max !== undefined ? `, at most ${e.max}` : '');

// A value in the block's JSON -> the text a field shows ('' when the key is absent).
export function formatValue(entry, v) {
  if (v === undefined) return '';
  if (typeof v === 'string') return v;
  return JSON.stringify(v);
}

// A block type's fields with the item's current values. `item` is the block's own JSON (or null).
export function fieldsFor(type, item) {
  return (PROPS[type] || []).filter((e) => !STRUCTURAL.has(e.key) && !(type === 'group' && e.key === 'blocks')).map((e) => {
    const v = item && typeof item === 'object' ? item[e.key] : undefined;
    return { key: e.key, kind: e.kind, help: e.help, min: e.min, max: e.max, values: e.values, label: e.label, group: e.group, form: e.form, type, entry: e,
      value: v, present: v !== undefined, text: formatValue(e, v) };
  });
}

// A row cell's fields (CELL_PROPS) with the cell's current values; kind and rect are not editable here.
export function cellFields(cell) {
  return CELL_PROPS.map((e) => {
    const v = cell && typeof cell === 'object' ? cell[e.key] : undefined;
    return { key: e.key, kind: e.kind, help: e.help, min: e.min, max: e.max, values: e.values, label: e.label || e.key, group: 'main', form: e.form, type: 'cell', entry: e,
      value: v, present: v !== undefined, text: formatValue(e, v) };
  });
}

// Everyday fields first (table order kept); the rest go under "More settings", except keys the block already sets.
export function splitGroups(fields) {
  const main = fields.filter((f) => f.group !== 'more' || f.present);
  return { main, more: fields.filter((f) => !main.includes(f)) };
}

// ---- small forms for the json keys that are a few named values (the raw JSON box stays one click away) ----
const C = (k, label) => ({ k, kind: 'colour', label });
const I = (k, label) => ({ k, kind: 'int', label });
const inks = (...names) => names.map((n) => C(n, n[0].toUpperCase() + n.slice(1)));
export const FORMS = {
  underline: [I('y', 'Line down from top'), C('ink', 'Colour'), { k: 'when', kind: 'enum', label: 'Shows', values: ['always', 'on', 'selected'] }, I('x', 'Starts across'), I('w', 'Width')],
  look: [C('bg', 'Fill'), C('ink', 'Text'), C('edge', 'Edge')],
  tones: inks('good', 'warn', 'off', 'on', 'alert'),
  frame: [{ k: 'art', kind: 'art', label: 'Picture' }, ...['l', 't', 'r', 'b'].map((k, i) => ({ k, kind: 'int', label: ['Slice left', 'Slice top', 'Slice right', 'Slice bottom'][i], arr: 'slice', i }))],
  scrollbar: [I('x', 'Offset from right edge'), I('w', 'Width'), C('track', 'Track'), C('thumb', 'Thumb')],
};
const INKS = { map: inks('panel', 'edge', 'grid', 'ring', 'text', 'dim'), chart: inks('panel', 'edge', 'text'), touchpad: inks('edge', 'cross', 'dot'),
  seal: inks('ground', 'bone', 'ember', 'blood', 'ash', 'violet') };
export const formFor = (type, entry) => (entry.form === 'inks' ? INKS[type] : FORMS[entry.form]) || null;

const isObj = (v) => v && typeof v === 'object' && !Array.isArray(v);
const intOk = (v) => Number.isInteger(v);
// Can the form show this value without dropping anything? (undefined = not set = yes)
export function formFits(spec, v) {
  if (v === undefined) return true;
  if (!isObj(v)) return false;
  const keys = new Set(spec.filter((f) => !f.arr).map((f) => f.k)), arr = spec.find((f) => f.arr);
  if (arr) keys.add(arr.arr);
  for (const [k, x] of Object.entries(v)) {
    if (!keys.has(k)) return false;
    if (arr && k === arr.arr) { if (!Array.isArray(x) || x.length !== 4 || !x.every(intOk)) return false; continue; }
    const f = spec.find((g) => g.k === k);
    if (f.kind === 'int' ? !intOk(x) : typeof x !== 'string' || (f.kind === 'enum' && !f.values.includes(x))) return false;
  }
  return true;
}
// The object's values as the texts the form's widgets hold ('' for a subfield that is not set).
export function formToTexts(spec, v) {
  const o = isObj(v) ? v : {}, out = {};
  for (const f of spec) out[f.k] = f.arr ? (Array.isArray(o[f.arr]) && o[f.arr][f.i] !== undefined ? String(o[f.arr][f.i]) : '') : o[f.k] === undefined ? '' : String(o[f.k]);
  return out;
}
// The widgets' texts -> {value} (undefined when all blank), or {error, key}. Blank subfields are left out.
export function formFromTexts(spec, texts) {
  const out = {}, nums = [];
  for (const f of spec) {
    const p = parseField(f.kind === 'enum' ? f : { ...f, kind: f.kind === 'int' ? 'int' : 'text' }, texts[f.k] === undefined ? '' : String(texts[f.k]).trim());
    if (p.error) return { error: `${f.label}: ${p.error}`, key: f.k };
    if (p.value === undefined) continue;
    if (f.arr) nums[f.i] = p.value; else out[f.k] = p.value;
  }
  const arr = spec.find((f) => f.arr);
  if (arr && nums.some((x) => x !== undefined)) {
    const four = Array.from({ length: 4 }, (_, i) => nums[i]);
    if (four.some((x) => x === undefined)) return { error: 'Give all four slice numbers, or none.', key: arr.k };
    out[arr.arr] = four;
  }
  return { value: Object.keys(out).length ? out : undefined };
}

// The block's own JSON in a parsed screen file: b is {item, child} from the bridge (-1 = none).
export function itemOf(file, b) {
  if (!file || !Array.isArray(file.blocks) || !b || b.item < 0) return null;
  const top = file.blocks[b.item];
  if (!top || typeof top !== 'object') return null;
  if (b.child < 0) return top;
  const c = Array.isArray(top.blocks) ? top.blocks[b.child] : null;
  return c && typeof c === 'object' ? c : null;
}

// The picture or font names theme.json lists (kind 'art' or 'fonts').
export function listed(themeJson, kind) {
  const a = themeJson && themeJson[kind];
  return Array.isArray(a) ? a.filter((x) => typeof x === 'string') : [];
}

// The picker's option list for on_tap / on_hold: [{label, items: [value]}] from tapOptions' [{action, group}]. A current value
// the loader would not offer (hand-written) comes first as its own entry, shown as "(current)".
const GROUP_LABEL = { go: 'Go to', move: 'Move', screen: 'This screen' };
export function tapGroups(options, current) {
  const out = [];
  if (current && !options.some((o) => o.action === current)) out.push({ label: null, items: [current] });
  for (const g of ['go', 'move', 'screen']) {
    const items = options.filter((o) => o.group === g).map((o) => o.action);
    if (items.length) out.push({ label: GROUP_LABEL[g], items });
  }
  return out;
}

// ---- DOM (untested) ----

const mk = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

// host: the container element. model: {title, note, locked, fields (fieldsFor), art: [names], fonts: [names], palette: roleColours()
// of the preview palette, ctx: {screens, engine} for the suggestions} or null, set(key, value) -> {ok, reason} (the editor's Edit).
// focusKey: put the focus in that field after this build; wantFocus(key) is called when a commit asks for the focus back.
let fields = [];                                     // the fields of the panel being built: {inputs, commit, dirty()}
const live = new Map();                              // host element -> its fields (the block panel and the cell panel are both live)
let moreOpen = false;                                // "More settings" stays as the user left it across rebuilds
const rawKeys = new Set();                           // form fields the user switched to the raw JSON box
// Commit the focused field if its text differs from what was last applied (a click on the canvas is about to change the
// selection and rebuild the panel). The commit goes to the block the field was built for, never the newly selected one.
export function flushPanel() {
  const a = typeof document !== 'undefined' ? document.activeElement : null;
  for (const list of live.values()) for (const f of list) if (f.inputs.includes(a) && f.dirty()) f.commit(false);
}

// One input for a value of `kind`: {root, input (the first focusable), get(), put(text), onPick(fn)} (onPick: a swatch, a colour
// pick or a select chose a value: commit now). `id` goes on `input`. Theme text only ever goes in as .value or textContent.
function widget(f, id, text, model, sugg, onPick) {
  const sel = (names, blank) => {
    const input = mk('select'), opts = ['', ...names]; if (text !== '' && !opts.includes(text)) opts.push(text);
    for (const n of opts) { const o = mk('option', '', n === '' ? blank : n); o.value = n; input.append(o); }
    input.value = text; input.addEventListener('change', onPick);
    return { root: input, input, get: () => input.value, put: (t) => { input.value = t; }, inputs: [input] };
  };
  if (f.kind === 'art' || f.kind === 'font' || f.kind === 'video') { const w = sel(f.kind === 'art' ? model.art : f.kind === 'video' ? model.videos || [] : model.fonts, '(none)'); w.input.id = id; return w; }
  if (f.kind === 'enum') { const w = sel(f.values, '(default)'); w.input.id = id; return w; }
  const input = mk('input'); input.type = f.kind === 'int' ? 'number' : 'text'; input.value = text; input.id = id;
  if (f.kind === 'int') { input.step = 1; if (f.min !== undefined) input.min = f.min; if (f.max !== undefined) input.max = f.max; }
  else { input.spellcheck = false; input.autocomplete = 'off'; if (f.kind === 'json') input.placeholder = 'JSON'; }
  const root = mk('div', 'pw'), inputs = [input];
  if (f.kind === 'int' && f.entry && f.entry.slider) {   // a slider beside the number (the number stays the value; leaving the slider applies it)
    const r = mk('input', 'pslider'); r.type = 'range'; r.min = f.min; r.max = f.max; r.step = 50; r.value = text === '' ? '' : text;
    if (text === '') r.value = String(f.entry.sample);
    r.setAttribute('aria-label', (f.label || f.key) + ' slider');
    r.addEventListener('input', () => { input.value = r.value; });
    r.addEventListener('change', onPick);
    input.addEventListener('input', () => { if (input.value !== '') r.value = input.value; });
    root.append(r); inputs.push(r);
  }
  if (sugg && sugg.length) {
    const dl = mk('datalist'); dl.id = id + '-l';
    for (const n of sugg) { const o = mk('option'); o.value = n; dl.append(o); }
    input.setAttribute('list', dl.id); root.append(dl);
  }
  if (f.kind === 'colour') {
    const sw = mk('div', 'swatches'), pick = mk('input', 'cpick'), css = (t) => (/^#[0-9a-fA-F]{6}$/.test(t) ? t : (model.palette || []).find((r) => r.role === t)?.css || '#000000');
    sw.setAttribute('role', 'group'); sw.setAttribute('aria-label', 'Palette colours (arrow keys move)');
    sw.addEventListener('keydown', (e) => {                  // one tab stop for the row; arrows walk it
      const bs = [...sw.children], i = bs.indexOf(e.target), d = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0;
      if (d && i >= 0 && bs[i + d]) { e.preventDefault(); bs[i + d].focus(); }
    });
    for (const r of model.palette || []) {
      const b = mk('button', 'swatch'); b.type = 'button'; b.style.background = r.css; b.title = r.role; b.setAttribute('aria-label', r.role); b.tabIndex = sw.children.length ? -1 : 0;
      b.addEventListener('click', () => { input.value = r.role; pick.value = r.css; onPick(); });
      sw.append(b); inputs.push(b);
    }
    pick.type = 'color'; pick.value = css(text); pick.title = 'Pick any colour'; pick.setAttribute('aria-label', 'Pick any colour (#rrggbb)');
    pick.addEventListener('change', () => { input.value = pick.value; onPick(); });
    input.addEventListener('input', () => { pick.value = css(input.value.trim()); });
    root.append(sw, pick); inputs.push(pick);
    root.append(input);
  } else root.append(input);
  // A number box with half-typed text ("-", "1e") reads as '' (= remove the key): answer '?' so it is refused instead.
  return { root, input, get: () => (input.validity && input.validity.badInput ? '?' : input.value), put: (t) => { input.value = t; }, inputs };
}

// The tap / hold picker: a select of what the loader takes here, plus "(none)" and "Type it..." (today's text box). Same
// interface as widget(). Theme text only ever goes in as .value or textContent.
const TYPE_IT = '\u0001type';
function tapPicker(f, id, text, options, onPick) {
  const select = mk('select'), input = mk('input'), root = mk('div', 'pw');
  select.id = id;
  const none = mk('option', '', '(none)'); none.value = ''; select.append(none);
  for (const g of tapGroups(options, text)) {
    const opt = (v, label) => { const o = mk('option', '', label); o.value = v; return o; };
    if (g.label === null) { select.insertBefore(opt(g.items[0], `${g.items[0]} (current)`), select.firstChild); continue; }
    const og = mk('optgroup'); og.label = g.label;
    for (const v of g.items) og.append(opt(v, v));
    select.append(og);
  }
  const typeIt = mk('option', '', 'Type it...'); typeIt.value = TYPE_IT; select.append(typeIt);
  select.value = text;
  input.type = 'text'; input.value = text; input.spellcheck = false; input.autocomplete = 'off'; input.hidden = true; input.setAttribute('aria-label', f.label || f.key);
  let typing = false;
  select.addEventListener('change', () => {
    if (select.value === TYPE_IT) { typing = true; input.hidden = false; input.focus(); return; }
    typing = false; input.hidden = true; input.value = select.value;
    onPick();
  });
  root.append(select, input);
  return { root, input: select, get: () => (typing ? input.value : select.value), put: (t) => { select.value = t; input.value = t; }, inputs: [select, input] };
}

function buildField(f, id, model, set, wantFocus, rebuild) {
  const wrap = mk('div', 'pfield'), label = mk('label', '', f.label || f.key), key = mk('small', 'pfkey', f.key);
  label.append(' ', key);
  const hint = mk('p', 'msg tiny pfhelp', f.help); hint.id = id + '-h';
  const err = mk('p', 'msg err pferr'); err.id = id + '-e'; err.setAttribute('role', 'alert');
  const spec = f.form ? formFor(f.type, f) : null, asForm = !!spec && !rawKeys.has(f.key) && formFits(spec, f.value);
  let read, sig, body, first, inputs = [];
  const sugg = suggestions(f.type, f.entry, model.ctx || {});
  const commitSoon = () => commit(true);
  if (asForm) {
    const texts = formToTexts(spec, f.value), subs = {};
    body = mk('div', 'pform'); body.setAttribute('role', 'group'); body.setAttribute('aria-labelledby', id + '-t');
    label.id = id + '-t';
    spec.forEach((sf, i) => {
      const sid = `${id}-${sf.k}`, row = mk('div', 'psub'), l = mk('label', '', sf.label); l.htmlFor = sid;
      const w = widget({ ...sf, kind: sf.kind }, sid, texts[sf.k], model, null, commitSoon);
      subs[sf.k] = w; inputs.push(...w.inputs); row.append(l, w.root); body.append(row);
      if (i === 0) first = w.input;
    });
    read = () => formFromTexts(spec, Object.fromEntries(Object.entries(subs).map(([k, w]) => [k, w.get()])));
    sig = () => spec.map((sf) => subs[sf.k].get()).join('\u0001');
  } else {
    const w = (f.key === 'on_tap' || f.key === 'on_hold') && model.tapOptions ? tapPicker(f, id, f.text, model.tapOptions(f.key), commitSoon) : widget(f, id, f.text, model, sugg, commitSoon);
    body = w.root; first = w.input; inputs = w.inputs;
    read = () => parseField(f, w.get()); sig = () => w.get();
    label.htmlFor = id;
  }
  for (const el of body.querySelectorAll('input,select,button')) { el.disabled = !!model.locked; if (el.type !== 'button' && el.type !== 'color' && !el.title) el.title = f.help; }
  let base = sig(), busy = false;
  function commit(viaEnter) {
    if (busy || sig() === base) return;
    const p = read();
    if (p.error) { err.textContent = p.error; return; }       // the field keeps what was typed
    busy = true;
    if (viaEnter) wantFocus(f.key);                          // the edit rebuilds the panel: ask for the focus back first
    const r = set(f.key, p.value);
    busy = false;
    if (!r.ok) { err.textContent = r.reason; return; }
    err.textContent = ''; base = sig();
  }
  fields.push({ key: f.key, first, inputs, commit, dirty: () => sig() !== base });
  body.addEventListener('keydown', (e) => { if (e.key === 'Enter' && e.target.tagName !== 'BUTTON') { e.preventDefault(); commit(true); } });
  wrap.addEventListener('focusout', (e) => { if (!wrap.contains(e.relatedTarget)) commit(false); });   // moving within the field is not leaving it
  wrap.append(label, body);
  if (spec) {                                                // the raw JSON box stays one click away
    const t = mk('button', 'pfraw', asForm ? 'Edit as JSON' : 'Use the form'); t.type = 'button'; t.disabled = !!model.locked || (!asForm && !formFits(spec, f.value));
    t.addEventListener('click', () => { if (asForm) rawKeys.add(f.key); else rawKeys.delete(f.key); wantFocus(f.key); rebuild(); });
    wrap.append(t);
  }
  wrap.append(hint, err);
  first.setAttribute('aria-describedby', `${id}-h ${id}-e`);
  return wrap;
}

export function renderPanel(host, model, set, focusKey, wantFocus, rebuild) {
  fields = []; live.set(host, fields);
  host.replaceChildren();
  if (!model) { host.append(mk('p', 'msg tiny', 'Select a block to see its properties.')); return; }
  host.append(mk('h3', 'panelhead', model.title));
  if (model.note) host.append(mk('p', 'msg tiny', model.note));
  const { main, more } = splitGroups(model.fields);
  let n = 0;
  const add = (parent, f) => parent.append(buildField(f, `${model.idp || 'pf'}-${n++}`, model, set, wantFocus, rebuild));
  main.forEach((f) => add(host, f));
  if (more.length) {
    const d = mk('details', 'pmore'); d.append(mk('summary', '', 'More settings'));
    d.open = moreOpen || more.some((f) => f.key === focusKey);
    d.addEventListener('toggle', () => { moreOpen = d.open; });
    more.forEach((f) => add(d, f));
    host.append(d);
  }
  if (focusKey) { const f = fields.find((x) => x.key === focusKey); if (f) setTimeout(() => f.first.focus()); }
}
