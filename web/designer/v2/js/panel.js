// Designer 2.0 (b2b): the property panel. The first half is pure (node-tested): parse a typed field, format a value,
// list a block's fields. The second half (createPanel) is thin DOM. The loader still judges every value; the panel only
// turns text into a JSON value. Theme text goes into the page with textContent / .value only, never innerHTML.
import { PROPS } from './props.js';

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
      return (entry.values || []).includes(s) ? { value: s } : { error: `one of: ${(entry.values || []).join(', ')}` };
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
    return { key: e.key, kind: e.kind, help: e.help, min: e.min, max: e.max, values: e.values, value: v, present: v !== undefined, text: formatValue(e, v) };
  });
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

// ---- DOM (untested) ----

const mk = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

// host: the container element. model: {title, note, locked, fields (fieldsFor), art: [names], fonts: [names]} or null,
// set(key, value) -> {ok, reason} (the editor's Edit). focusKey: put the focus in that field after this build;
// wantFocus(key) is called when Enter commits, before set(), so the rebuild it causes can restore the focus.
let fields = [];                                     // the live fields: {input, commit, dirty()}
// Commit the focused field if its text differs from what was last applied (a click on the canvas is about to change the
// selection and rebuild the panel). The commit goes to the block the field was built for, never the newly selected one.
export function flushPanel() {
  const a = typeof document !== 'undefined' ? document.activeElement : null;
  for (const f of fields) if (f.input === a && f.dirty()) f.commit(false);
}

export function renderPanel(host, model, set, focusKey, wantFocus) {
  fields = [];
  host.replaceChildren();
  if (!model) { host.append(mk('p', 'msg tiny', 'Select a block to see its properties.')); return; }
  host.append(mk('h3', 'panelhead', model.title));
  if (model.note) host.append(mk('p', 'msg tiny', model.note));
  model.fields.forEach((f, i) => {
    const id = `pf-${i}`, wrap = mk('div', 'pfield');
    const label = mk('label', '', f.key); label.htmlFor = id;
    let input;
    if (f.kind === 'art' || f.kind === 'font') {
      input = mk('select');
      const names = f.kind === 'art' ? model.art : model.fonts;
      const opts = ['', ...names]; if (f.text !== '' && !opts.includes(f.text)) opts.push(f.text);
      for (const n of opts) { const o = mk('option', '', n === '' ? '(none)' : n); o.value = n; input.append(o); }
      input.value = f.text;
    } else if (f.kind === 'enum') {
      input = mk('select');
      const opts = ['', ...f.values]; if (f.text !== '' && !opts.includes(f.text)) opts.push(f.text);
      for (const n of opts) { const o = mk('option', '', n === '' ? '(default)' : n); o.value = n; input.append(o); }
      input.value = f.text;
    } else {
      input = mk('input'); input.type = 'text'; input.value = f.text; input.spellcheck = false; input.autocomplete = 'off';
      input.placeholder = f.kind === 'json' ? 'JSON' : '';
    }
    input.id = id; input.disabled = !!model.locked; input.title = f.help;
    const hint = mk('p', 'msg tiny pfhelp', f.help); hint.id = id + '-h';
    const err = mk('p', 'msg err pferr'); err.id = id + '-e'; err.setAttribute('role', 'alert');
    input.setAttribute('aria-describedby', `${id}-h ${id}-e`);
    let base = f.text, busy = false;
    const commit = (viaEnter) => {
      if (busy || input.value === base) return;
      const p = parseField(f, input.value);
      if (p.error) { err.textContent = p.error; return; }   // the field keeps what was typed
      busy = true;
      if (viaEnter) wantFocus(f.key);                 // the edit rebuilds the panel: ask for the focus back first
      const r = set(f.key, p.value);
      busy = false;
      if (!r.ok) { err.textContent = r.reason; return; }
      err.textContent = ''; base = input.value;
    };
    fields.push({ input, commit, dirty: () => input.value !== base });
    input.addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); commit(true); } });
    input.addEventListener('blur', () => commit(false));
    if (input.tagName === 'SELECT') input.addEventListener('change', () => commit(true));
    wrap.append(label, input, hint, err);
    host.append(wrap);
    if (focusKey === f.key) setTimeout(() => { const e = host.querySelector(`#${id}`); if (e) e.focus(); });
  });
}
