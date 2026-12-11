// Designer 2.0: the editor page. The theme is untrusted: everything from it goes in with textContent.
import { createV2, problemLine, ALERT_LINES } from './bridge.js';
import { themeFiles, readZip, readSelected, fetchBuiltin, loadGalleryTheme, capFor } from './files.js';
import { createEditor } from './editor.js';
import { attach, downloadGate, rowAdapter, v2ShareState } from './canvas.js';
import { fieldsFor, cellFields, itemOf, listed, renderPanel, flushPanel } from './panel.js';
import { createAutosave, idbStore, memoryStore } from './autosave.js';
import { screenRows } from './screens.js';
import { PROPS } from './props.js';
import { shareUrl, THEMES_SITE, createShareInfo } from '../../js/share.js';
import { initTabs } from './tabs.js';
import { layoutMap, drawMap } from './map.js';
import { createTryIt, HOLD_MS } from './tryit.js';
import { defaultWords } from './alertwords.js';
import { checksTable, meterText, alertNote } from './checks.js';
import { CAPS, NAME_RULE, suggestName, pictureBytes, fontBytes, videoBytes, renderAssetList } from './assets.js';
import { installV2, installGate, canInstall, installFailNote, planV2Install, defaultFolder } from './v2install.js';
import { wrapWebSerial, usbSupported, folderOk, Cancelled, ESP_NATIVE_USB, BAUD } from '../../js/usbinstall.js';

const $ = (id) => document.getElementById(id);
const LABEL = { green: 'fast enough', amber: 'near the limit', red: 'too slow' };
let autosave = null;                                 // set in boot(): IndexedDB, or memory when the browser has none
let showLeft = () => {}, showRight = () => {}, lastSelK = null;
let v2 = null, theme = null, sel = 0, ed = null, overlay = null, focusKey = null;
let meters = [], alerts = [], navNow = null;                      // the meters and navigation of the loaded theme: computed once per refresh (computeMeters)
let tryMode = null;                                  // Try it (tryit.js), made in boot()
let rowOverlay = null, rowKey = '', rowSize = { w: 480, h: 44 }, rowFocus = null;   // the row template editor (a list's first row)

const ALERT_TYPE = 16;                               // the loader's block type number for alert (blocks(): theme.h B_ALERT)
const verdict = (text, cls) => { const e = $('verdict'); e.textContent = text; e.className = 'verdict ' + (cls || ''); };
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
const heading = (text) => { $('themehead').textContent = text || ''; };
const palette = () => +$('palette').value || 0;
const mode = () => ($('modewrap').hidden ? '' : $('mode').value);
let modeFor = null;                                  // the screen id the mode box was built for
function syncMode() {                                // the box lists the screen's modes; a different screen resets it to As sampled
  const ms = v2 && theme && theme.screens[sel] ? v2.modes(sel) : [], id = theme && theme.screens[sel] ? theme.screens[sel].id : null;
  const box = $('mode'), keep = id === modeFor ? box.value : '';
  box.replaceChildren();
  const o0 = el('option', '', 'As sampled'); o0.value = ''; box.append(o0);
  for (const m of ms) { const o = el('option', '', m); o.value = m; box.append(o); }
  box.value = ms.includes(keep) ? keep : '';
  modeFor = id; $('modewrap').hidden = ms.length === 0;
  syncFire(ms);
}

const FIRE_MODE = { low: 'scan.alert.low', med: 'scan.alert.med', high: 'scan.alert.high' };
function syncFire(ms) {                              // Fire alert: Scan screens only; it is the Mode box's alert modes under another name
  const scan = ms.includes('scan.alert'), box = $('firealert'), cur = $('mode').value;
  $('firewrap').hidden = !scan;
  box.value = Object.keys(FIRE_MODE).find((k) => FIRE_MODE[k] === cur) || 'off';
  const lv = fireLevel();
  if (fx && (fx.screen !== sel || fx.level !== lv)) stopFire();
  $('replayalert').hidden = !(lv >= 0 && v2 && theme && v2.alertTiming(sel, lv));
}
function fireAlertEdit() {                           // off puts the Mode box back to As sampled, only when it showed an alert
  const v = $('firealert').value, m = $('mode'), cur = m.value;
  if (v !== 'off') m.value = FIRE_MODE[v]; else if (Object.values(FIRE_MODE).includes(cur) || cur === 'scan.alert') m.value = '';
  syncFire(v2.modes(sel));
  if (fireLevel() >= 0) playFire();                  // a video alert block plays its in, a 2 s hold and its out (playFire: else nothing)
  if (theme) { drawFrame(); if (overlay) overlay.render(); }
}

// ---- 2.0 alerts, layer 2: the static preview's Fire alert on a video alert block ----
// The runner's own timeline (bridge renderAlert, v2view::drawAlert): the in from the alert's first frame, a HOLD_MS hold, then the
// dismiss and its out, then a short rest on the screen without the alert. Out of the animation (and while the lines are moved
// on the stage) the frame is the hold, settled. A rite or a clip has no timeline: the Mode box's forced mode draws it, as before.
const FIRE_LEVEL = { low: 0, med: 1, high: 2 }, SETTLED_MS = 3000, REST_MS = 600;
let fx = null;                                       // {screen, level, t, t0, raf}: the animation in progress
function fireLevel() { return $('firewrap').hidden ? -1 : FIRE_LEVEL[$('firealert').value] ?? -1; }
function stopFire() { if (fx) { cancelAnimationFrame(fx.raf); fx = null; } }
function playFire() {
  stopFire();
  const lv = fireLevel(), t = lv >= 0 ? v2.alertTiming(sel, lv) : null;
  if (!t || wordsOverlay) return;
  fx = { screen: sel, level: lv, t, t0: performance.now(), raf: 0 };
  const step = () => {
    if (!fx) return;
    drawFrame();
    if (performance.now() - fx.t0 < fx.t.inMs + HOLD_MS + fx.t.outMs + REST_MS) fx.raf = requestAnimationFrame(step);
    else { fx = null; drawFrame(); }
  };
  fx.raf = requestAnimationFrame(step);
}
// The Fire alert's frame now, or null when it does not apply (then the Mode box's forced mode draws).
function alertFrame() {
  if (!v2 || !theme) return null;
  if (wordsOverlay) { const t = v2.alertTiming(sel, wordsLevel); return t ? v2.renderAlert(sel, palette(), wordsLevel, t.inMs + SETTLED_MS, -1) : null; }
  const lv = fireLevel();
  if (lv < 0) return null;
  if (fx && fx.screen === sel && fx.level === lv) return v2.renderAlert(sel, palette(), lv, performance.now() - fx.t0, fx.t.inMs + HOLD_MS);
  const t = v2.alertTiming(sel, lv);
  return t ? v2.renderAlert(sel, palette(), lv, t.inMs + SETTLED_MS, -1) : null;
}

function showIgnored(list) {
  $('ignored').textContent = list.length ? `Ignored (not part of a theme): ${list.join(', ')}` : '';
}

function drawFrame() {                               // the picture only (cheap enough for every drag step)
  const img = alertFrame() || v2.renderMode(sel, palette(), mode());
  const g = $('view').getContext('2d');
  if (img) g.putImageData(img, 0, 0); else g.clearRect(0, 0, 480, 320);
  drawRow();
}

let mapShown = false;
function showView(map) {                             // Screen | Map above the canvas
  mapShown = map;
  $('mapwrap').hidden = !map; $('host').hidden = map;
  $('viewscreen').setAttribute('aria-pressed', String(!map)); $('viewmap').setAttribute('aria-pressed', String(map));
  buildMap();
}
function buildMap() {                                // rebuilt on every refresh while shown; the loader's nav() and the editor's labels
  if (!mapShown || !theme || !v2 || !ed) return;
  const m = layoutMap(theme.screens, navNow || v2.nav(), theme.start, (from, block) => { const b = ed.blocks(from)[block]; return b ? b.label : ''; });
  drawMap($('map'), m, (i) => { sel = i; if (overlay) overlay.select(null); showView(false); drawSelected(); });
}

function drawSelected() {
  const pal = palette(), s = theme.screens[sel];
  syncMode();
  $('shown').textContent = s.id;
  drawFrame();
  const m = meters[sel] || null;
  const set = (id, v) => { $(id).textContent = v === undefined ? '' : String(v); };
  set('m-entry', m && m.entry); set('m-avg', m && m.avg); set('m-slow', m && m.slow);
  const al = alerts[sel] || null;
  $('m-alertrow').hidden = !al;
  set('m-alert', al && `~${al.worst}`); set('m-balert', al && al.budgetAvg);
  const isScan = v2.modes(sel).includes('scan.alert');
  $('m-alertnote').textContent = alertNote(isScan, v2.blocks(sel).some((b) => b.type === ALERT_TYPE));
  set('m-bentry', m && m.budgetEntry); set('m-bavg', m && m.budgetAvg); set('m-bslow', m && m.budgetSlow);
  $('m-status').textContent = m ? `${m.status}: ${LABEL[m.status]}` : 'No meter for this screen.';
  for (const b of $('screens').querySelectorAll('button')) b.setAttribute('aria-current', String(+b.dataset.i === sel));
  if (overlay) overlay.render();
  buildBlocks(); buildAddBlocks(); updateScreenTools(); buildMap();
}

function computeMeters() {                           // the only uv2_meter / uv2_reachable calls per refresh; the list, tooltips, gate and checks share them
  meters = theme && v2 ? theme.screens.map((_, i) => v2.meter(i, palette())) : [];
  alerts = theme && v2 ? theme.screens.map((_, i) => v2.alertMeter(i, palette())) : [];
  navNow = theme && v2 ? v2.nav() : null;
}

const DOT_TEXT = { green: 'fast enough', amber: 'near the limit', red: 'too slow', '': 'no meter' };
function buildChecks() {                             // the Checks tab: a header and one row per screen (checks.js decides, this draws)
  const head = $('checkhead'), body = $('checkbody'); body.replaceChildren();
  if (!theme) { head.textContent = ''; return; }
  const t = checksTable(theme, meters, navNow ? navNow.reachable : [], alerts);
  head.textContent = t.header; head.className = 'checkhead ' + (t.ready ? 'ok' : 'bad');
  for (const r of t.rows) {
    const tr = el('tr', r.screen >= 0 ? 'clickable' : '');
    const name = el('td'); const b = el('button', 'linkbtn', r.id); b.type = 'button'; b.disabled = r.screen < 0; b.title = r.kind;
    if (r.screen >= 0) b.addEventListener('click', () => { if (tryMode && tryMode.running()) return; sel = r.screen; if (overlay) overlay.select(null); showView(false); drawSelected(); });
    name.append(b);
    const st = el('td'); st.append(el('span', 'dot ' + r.status), el('span', 'lbl ' + r.status, DOT_TEXT[r.status]));
    tr.append(name, st, el('td', 'num', meterText(r.entryPct)), el('td', 'num', meterText(r.avgPct)), el('td', 'num', meterText(r.slowPct)), el('td', 'num', meterText(r.alertPct)),
      el('td', r.reachable ? '' : 'warn', r.reachable ? 'yes' : 'no'), el('td', r.problems ? 'warn' : '', String(r.problems)));
    body.append(tr);
  }
}

function buildList() {
  computeMeters();
  const ul = $('screens'); ul.replaceChildren();
  const rows = screenRows(theme, ed ? parsed('theme.json') : null);
  rows.forEach((r) => {
    const i = r.screen, m = meters[i] || null;
    const b = el('button'); b.type = 'button'; b.dataset.i = i;
    b.append(el('span', 'dot ' + (m ? m.status : '')), el('span', 'id', r.id));
    if (!r.plain) b.append(el('span', 'eng', 'device screen'));
    if (m) b.append(el('span', 'lbl ' + m.status, m.status));
    if (r.start) b.append(el('span', 'start', 'start'));
    if (r.menu) b.append(el('span', 'start', 'menu'));
    if (r.unreachable) b.append(el('span', 'warn', 'nothing leads here yet'));
    b.title = m ? `meter: ${m.status} (${LABEL[m.status]})` : '';
    b.addEventListener('click', () => { sel = i; if (overlay) overlay.select(null); drawSelected(); });
    const li = el('li'); li.append(b); ul.append(li);
  });
  buildChecks();
}

// The screens panel: the name box and buttons. Each edit is judged by the loader; a refusal shows its reason.
let bgFor = '';
function updateScreenTools() {
  const plain = !!ed && !!theme && !!theme.screens[sel] && ed.isPlain(sel);
  for (const id of ['scrdup', 'scrren', 'scrdel']) $(id).disabled = !plain;
  const id = theme && theme.screens[sel] ? theme.screens[sel].id : '';
  if (id !== bgFor) {                                // the box follows the selected screen, unless the user is typing in it
    bgFor = id;
    const bg = ed && id ? parsed(`screens/${id}.json`) : null;
    $('scrbg').value = bg && typeof bg.bg === 'string' ? bg.bg : '';
  }
  const dl = $('scrbg-l');
  if (v2 && dl.children.length === 0) for (const r of v2.roleColours(palette())) { const o = el('option'); o.value = r.role; dl.append(o); }
}
function screenEdit(run, say) {                      // run -> {ok, reason, changed, ...}; refresh, then select by id (indexes move)
  if (!ed) return;
  flushPanel();
  const before = theme.screens[sel] ? theme.screens[sel].id : null;
  const r = run();
  if (!r.ok) { $('scrmsg').textContent = r.reason; return; }
  $('scrmsg').textContent = '';
  if (!r.changed) { $('editstatus').textContent = 'No change.'; return; }
  const want = say && say.select !== undefined ? say.select : before;
  $('editstatus').textContent = say && say.text ? say.text(r) : '';
  if (overlay) overlay.select(null);
  forceJson = true; bgFor = '';
  theme = ed.result;
  const at = theme.screens.findIndex((x) => x.id === want);
  sel = at >= 0 ? at : Math.max(0, theme.start);
  refresh();
}
const typedName = () => $('scrname').value.trim();
function wireScreens() {
  const cur = () => (theme && theme.screens[sel] ? theme.screens[sel].id : '');
  $('scradd').addEventListener('click', () => { const n = typedName(); screenEdit(() => ed.addScreen(n), { select: n, text: () => `Added ${n}. Nothing leads to it yet: give a button go:${n}.` }); });
  $('scrdup').addEventListener('click', () => { const n = typedName(), from = cur(); screenEdit(() => ed.duplicateScreen(sel, n), { select: n, text: () => `Duplicated ${from} as ${n}.` }); });
  $('scrren').addEventListener('click', () => { const n = typedName(), from = cur(); screenEdit(() => ed.renameScreen(sel, n), { select: n, text: () => `Renamed ${from} to ${n}.` }); });
  $('scrdel').addEventListener('click', () => {
    const id = cur();
    if (!id || !confirm(`Delete the screen ${id}?`)) return;
    screenEdit(() => ed.deleteScreen(sel), { select: '', text: (r) => `Deleted ${id}.${r.retargeted && r.retargeted.length ? ` ${r.retargeted.length} tap${r.retargeted.length === 1 ? '' : 's'} that led to ${id} now go back.` : ''}` });
  });
  $('scrstart').addEventListener('click', () => { const id = cur(); screenEdit(() => ed.setStart(sel), { text: () => `${id} is the start screen.` }); });
  $('scrmenu').addEventListener('click', () => { const id = cur(); screenEdit(() => ed.setMenu(sel), { text: () => `${id} is the menu screen.` }); });
  $('scrbgset').addEventListener('click', () => { const v = $('scrbg').value.trim(), id = cur(); screenEdit(() => ed.setScreenBg(sel, v === '' ? undefined : v), { text: () => (v === '' ? `${id} has the default background.` : `${id} background is ${v}.`) }); });
  $('scrname').addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); $('scradd').click(); } });
}

function buildBlocks() {                             // the selected screen's blocks by name, in draw order (later = on top)
  const ul = $('blocklist'); ul.replaceChildren();
  if (!ed || !overlay) return;
  const cur = overlay.selected(), bl = ed.blocks(sel);
  const sig = (theme.screens[sel] ? theme.screens[sel].id : '') + '|' + bl.map((b) => `${b.item}.${b.child}.${b.label}`).join('|');
  if (sig !== tickedFor) { tickedFor = sig; ticked.clear(); }   // another screen or other blocks: the old ticks mean other blocks now
  bl.forEach((b, k) => {
    const li = el('li', (b.locked ? 'locked' : '') + (b.set ? ' fromset' : ''));
    if (b.group < 0 && b.set === null && !b.locked && b.item >= 0) {   // a whole top-level block of this screen: it can go into a new set
      const cb = el('input'); cb.type = 'checkbox'; cb.dataset.k = k; cb.checked = ticked.has(k);
      cb.setAttribute('aria-label', `Tick ${b.label} for a new set`);
      cb.addEventListener('change', () => { if (cb.checked) ticked.add(k); else ticked.delete(k); updateSetTools(); });
      li.append(cb);
    }
    const btn = el('button'); btn.type = 'button';
    btn.setAttribute('aria-current', String(!!cur && cur.k === k));
    btn.append(el('span', 'id' + (b.group >= 0 ? ' child' : ''), b.label));
    if (b.set) btn.append(el('span', 'eng', b.locked ? 'set, locked' : 'set'));
    btn.title = b.locked ? `${b.label}: ${b.lockReason || 'locked'}` : b.set ? `${b.label}: an edit changes the set` : b.label;
    btn.addEventListener('click', () => overlay.select(k));
    li.append(btn); ul.append(li);
  });
  updateSetTools();
}

// ---- sets: blocks shared by several screens ----
const ticked = new Set();                            // block indexes ticked in the list (cleared when the screen or the blocks change)
let tickedFor = '';
function updateSetTools() {
  if (!ed || !theme || !theme.screens[sel]) return;
  $('setmake').disabled = ticked.size === 0;
  const ids = ed.setIds(), pick = $('setpick');
  if (ids.join('|') !== [...pick.options].map((o) => o.value).join('|')) {
    const keep = pick.value;
    pick.replaceChildren(...ids.map((x) => { const o = el('option', '', x); o.value = x; return o; }));
    if (ids.includes(keep)) pick.value = keep;
  }
  $('setinclude').disabled = ids.length === 0;
  const s = overlay && overlay.selected();
  $('setdetach').disabled = !s || !s.set;
  const n = s && s.set ? ed.setUsers(s.set).length : 0;
  $('setnote').textContent = s && s.set ? `From set ${s.set}, on ${n} screen${n === 1 ? '' : 's'}: an edit changes all of them.` : '';
}
function setEdit(run, text) {                        // one set edit: the loader judges it; the reason or the result goes to the status lines
  if (!ed) return;
  flushPanel();
  const r = run();
  if (!r.ok) { $('setmsg').textContent = r.reason; return; }
  $('setmsg').textContent = '';
  if (!r.changed) { $('editstatus').textContent = 'No change.'; return; }
  $('editstatus').textContent = text;
  ticked.clear();
  if (overlay) overlay.select(null);
  forceJson = true; theme = ed.result; refresh();
}
function wireSets() {
  $('setmake').addEventListener('click', () => {
    const n = $('setname').value.trim(), ks = [...ticked].sort((a, b) => a - b), scr = sel;
    setEdit(() => ed.makeSet(scr, ks, n), `Made the set ${n} from ${ks.length} block${ks.length === 1 ? '' : 's'}. Screens that include it share them.`);
    if ($('setmsg').textContent === '') $('setname').value = '';
  });
  $('setinclude').addEventListener('click', () => { const id = $('setpick').value; setEdit(() => ed.includeSet(sel, id), `Included the set ${id} on this screen.`); });
  $('setdetach').addEventListener('click', () => {
    const s = overlay && overlay.selected();
    if (!s || !s.set) return;
    const id = s.set;
    setEdit(() => ed.detach(sel, s.k), `Detached the set ${id} on this screen: its blocks are now ordinary here.`);
  });
}

function buildAddBlocks() {                          // one button per block type; the loader says which fit (15 probes, once per edit or screen)
  const host = $('palette-add'); host.replaceChildren();
  if (!ed || !theme || !theme.screens[sel]) return;
  for (const type of Object.keys(PROPS)) {
    const c = ed.canAdd(sel, type);
    const b = el('button', 'btn small', type); b.type = 'button';
    b.disabled = !c.ok; b.title = c.ok ? `Add a ${type} block` : c.reason;
    b.addEventListener('click', () => {
      flushPanel();
      const r = ed.addBlock(sel, type);
      if (!r.ok) { $('addmsg').textContent = r.reason; return; }
      $('addmsg').textContent = ''; showLeft('blocks');
      $('editstatus').textContent = `Added a ${type} block.`;
      if (overlay) overlay.select(null);
      forceJson = true; refresh();
      if (overlay) overlay.select(r.k);
    });
    host.append(b);
  }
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

function statuses() { return theme.screens.map((_, i) => (meters[i] ? meters[i].status : '')); }

const dec = new TextDecoder();
function parsed(path) { try { return JSON.parse(dec.decode(ed.files().get(path).bytes)); } catch { return null; } }

function srcOf(b) { return b.setAt ? { path: `sets/${b.set}.json`, b: { ...b, ...b.setAt } } : { path: b.path, b }; }   // where a block's JSON lives

let building = false;                                // buildPanel is not re-entered (a commit inside a rebuild would nest)
function buildPanel() {                              // the selected block's fields, from the current files
  if (building) return;
  flushPanel();                                      // typed text goes to the block it was typed for before the panel changes
  building = true;
  try { buildPanelNow(); } finally { building = false; }
}
function buildPanelNow() {
  const host = $('panel'), s = overlay && overlay.selected();
  const b = s ? ed.blocks(sel)[s.k] : null;
  if (!b) { renderPanel(host, null); return; }
  const at = srcOf(b);                               // a set copy is read and edited in its set file
  const item = itemOf(parsed(at.path), at.b);
  if (b.locked || !item || typeof item.type !== 'string') {
    renderPanel(host, { title: b.label, note: b.locked ? `This block is locked: ${b.lockReason || 'it cannot be edited here'}.` : 'This block\'s type cannot be read.', locked: true, fields: [] }, null);
    return;
  }
  const fields = fieldsFor(item.type, item);
  if (item.type === 'alert' && item.video !== undefined)   // a video block: its transitions are everyday settings
    for (const f of fields) if (['in', 'in_ms', 'out', 'out_ms'].includes(f.key)) f.group = 'main';
  const model = { title: b.label, note: 'Blank removes the key (the device default). Enter or leaving the field applies it.', locked: false,
    fields, art: listed(parsed('theme.json'), 'art'), fonts: listed(parsed('theme.json'), 'fonts'), videos: listed(parsed('theme.json'), 'videos'),
    palette: v2.roleColours(palette()),              // the roles as the preview palette paints them (the swatches follow the picker)
    ctx: { screens: theme.screens.map((x) => x.id), modes: v2.modes(sel), engine: ed.screenEngine(sel) } };
  const k = s.k, scr = sel, want = focusKey; focusKey = null;
  model.tapOptions = (key) => ed.tapOptions(scr, k, key);
  renderPanel(host, model, (key, value) => {
    const r = ed.setKey(scr, k, key, value);
    if (r.ok && r.changed) { $('editstatus').textContent = ''; refresh(); }
    return r;
  }, want, (key) => { focusKey = key; }, () => buildPanel());
}

// ---- the row template editor: a selected list's first row, its cells as boxes ----
function dropRow() {
  if (rowOverlay) { rowOverlay.destroy(); rowOverlay = null; }
  rowKey = ''; $('rowcard').hidden = true; $('rowpanel').replaceChildren();
}
function drawRow() {                                 // the list's first row, cropped from the screen's picture
  if (!rowOverlay || !v2) return;
  const s = overlay && overlay.selected(), b = s && ed ? ed.blocks(sel)[s.k] : null;
  if (!b) return;
  const c = $('rowview'), g = c.getContext('2d'), img = v2.renderMode(sel, palette(), mode());
  if (c.width !== rowSize.w || c.height !== rowSize.h) { c.width = rowSize.w; c.height = rowSize.h; }
  if (img) g.putImageData(img, -b.x, -b.y, b.x, b.y, rowSize.w, rowSize.h); else g.clearRect(0, 0, c.width, c.height);
}
function updateRow() {
  const s = overlay && ed ? overlay.selected() : null;
  const r = s && !s.locked ? ed.rowOf(sel, s.k) : null;
  if (!r || r.err === 'not a list') { dropRow(); return; }
  $('rowcard').hidden = false;
  $('rowedit').hidden = !!r.err;
  $('rowmsg').textContent = r.err ? r.err : '';
  if (r.err) { if (rowOverlay) { rowOverlay.destroy(); rowOverlay = null; } rowKey = ''; return; }
  rowSize = { w: r.w, h: r.h };
  const key = `${theme.screens[sel].id}|${s.k}`;
  const host = $('rowhost');
  host.style.width = `${Math.min(r.w * 2, 960)}px`;
  if (key !== rowKey || !rowOverlay) {
    if (rowOverlay) rowOverlay.destroy();
    rowKey = key; rowFocus = null;
    const k = s.k;
    rowOverlay = attach(host, $('rowview'), rowAdapter(ed, sel, k), {
      screen: () => sel, size: () => rowSize, frame: () => drawFrame(), refresh: () => refresh(),
      status: (t) => { $('editstatus').textContent = t; },
      changed: () => { updateRowTools(); buildRowPanel(); },
      beforeSelect: () => flushPanel(),
    });
  } else rowOverlay.render();
  drawRow(); buildRowAdd(); updateRowTools(); buildRowPanel();
}
function updateRowTools() {
  const c = rowOverlay && rowOverlay.selected();
  $('rowdup').disabled = !c; $('rowdel').disabled = !c;
}
function buildRowAdd() {                             // the loader says which cell kinds fit (one probe set per kind)
  const host = $('rowadd'), s = overlay && overlay.selected();
  host.replaceChildren();
  if (!s) return;
  for (const kind of ['text', 'box', 'frame', 'meter']) {
    const b = el('button', 'btn small', kind); b.type = 'button';
    const ok = ed.canAddCell(sel, s.k, kind);
    b.disabled = !ok; b.title = ok ? `Add a ${kind} cell` : `A ${kind} cell does not fit this row`;
    b.addEventListener('click', () => {
      flushPanel();
      const r = ed.addCell(sel, s.k, kind);
      if (!r.ok) { $('rowmsg').textContent = r.reason; return; }
      $('rowmsg').textContent = ''; $('editstatus').textContent = `Added a ${kind} cell.`;
      forceJson = true; refresh();
      if (rowOverlay) rowOverlay.select(r.c);
    });
    host.append(b);
  }
}
let buildingRow = false;
function buildRowPanel() {
  if (buildingRow) return;
  flushPanel();
  buildingRow = true;
  try { buildRowPanelNow(); } finally { buildingRow = false; }
}
function buildRowPanelNow() {
  const host = $('rowpanel'), s = overlay && overlay.selected(), c = rowOverlay && rowOverlay.selected();
  if (!s || !c || !ed) { renderPanel(host, null); host.replaceChildren(el('p', 'msg tiny', 'Select a cell to see its properties.')); return; }
  const b = ed.blocks(sel)[s.k], row = ed.rowOf(sel, s.k), cell = row.cells && row.cells[c.k];
  const at = b && cell ? srcOf(b) : null, item = at ? itemOf(parsed(at.path), at.b) : null, raw = item && Array.isArray(item.rows) ? item.rows[c.k] : null;
  if (!cell || !raw || typeof raw !== 'object') { renderPanel(host, { title: 'Cell', note: 'This cell cannot be read.', locked: true, fields: [] }, null); return; }
  const model = { title: cell.label, idp: 'cf', note: 'Blank removes the key (the device default). Enter or leaving the field applies it.', locked: false,
    fields: cellFields(raw), art: [], fonts: [], palette: v2.roleColours(palette()),
    ctx: { rowFields: row.fields, screens: theme.screens.map((x) => x.id) } };
  const k = s.k, scr = sel, ci = c.k, want = rowFocus; rowFocus = null;
  renderPanel(host, model, (key, value) => {
    const r = ed.setCellKey(scr, k, ci, key, value);
    if (r.ok && r.changed) { $('editstatus').textContent = ''; refresh(); }
    return r;
  }, want, (key) => { rowFocus = key; }, () => buildRowPanel());
}

const JSON_FILES = /^(theme\.json|(screens|sets)\/[^/]+\.json)$/;
let jBase = '', jFile = '';                          // the text and file the box was last loaded with (dirty = the box differs)
const jsonDirty = () => !!ed && $('jtext').value !== jBase;
function jsonFiles() { return [...ed.files().keys()].filter((p) => JSON_FILES.test(p)).sort((a, b) => (a === 'theme.json' ? -1 : b === 'theme.json' ? 1 : a < b ? -1 : 1)); }
function showJson(force) {                           // refresh the file list; reload the box unless the user is mid-edit
  const sel_ = $('jfile'), names = jsonFiles(), cur = names.includes(sel_.value) ? sel_.value : names[0];
  if (names.join('|') !== [...sel_.options].map((o) => o.value).join('|')) {
    sel_.replaceChildren(...names.map((n) => { const o = el('option', '', n); o.value = n; return o; }));
  }
  const changedFile = sel_.value !== cur;
  const box = $('jtext');
  if (!cur) { sel_.value = cur; box.value = ''; jBase = ''; jFile = ''; return; }
  if (jsonDirty() && jFile && names.includes(jFile)) {   // the user is mid-edit: only a confirmed reload may drop the text
    sel_.value = jFile;
    if (force && !confirm('The file changed and the JSON box has text you have not applied. Drop your text?')) { $('jstatus').textContent = 'The file changed; your text is not applied.'; return; }
    if (!force) return;
  }
  sel_.value = cur;
  if (force || changedFile || box.value === jBase) { jBase = dec.decode(ed.files().get(cur).bytes); jFile = cur; box.value = jBase; }
}

function updateTools() {
  if (!ed) return;
  updateScreenTools();
  const s = overlay && overlay.selected(), can = !!s && !s.locked;
  $('undo').disabled = !ed.canUndo; $('redo').disabled = !ed.canRedo;
  for (const id of ['forward', 'back', 'dup', 'del']) $(id).disabled = !can;
  const g = downloadGate(ed.result, statuses());
  $('download').disabled = !g.ok; $('dlnote').textContent = g.why;
  $('share').disabled = !v2ShareState(g, theme.name, shareInfo.galleryName).enabled;
  updateInstall();
  buildBlocks(); buildPanel(); buildAssets(); updateRow(); buildAlertCard();
}

// ---- 2.0 alerts, layer 2: the alert block's card (what it plays, its video, its words) ----
const alertMsg = (t) => { $('alertmsg').textContent = t; };
let wordsOverlay = null, wordsFor = null, wordsLevel = 2, wordsLine = null, srcWant = null;   // the lines on the stage (an attach() over wordshost)
function selectedAlert() {                           // the selected alert block {k, b, item}, or null
  const s = overlay && overlay.selected(), b = s && ed ? ed.blocks(sel)[s.k] : null;
  if (!b || b.locked) return null;
  const at = srcOf(b), item = itemOf(parsed(at.path), at.b);
  return item && item.type === 'alert' ? { k: s.k, b, item } : null;
}
function alertEdit(run, say) {                       // one edit of the alert block: the loader judges it
  if (!ed) return false;
  flushPanel();
  const r = run();
  if (!r.ok) { alertMsg(r.reason); buildAlertCard(); return false; }
  alertMsg(say || '');
  if (r.changed) { forceJson = true; refresh(); }
  return true;
}
function buildAlertCard() {
  const a = selectedAlert();
  $('alertcard').hidden = !a;
  if (!a) { srcWant = null; if (wordsOverlay) stopWords(); return; }
  if (wordsOverlay && (wordsFor.screen !== sel || wordsFor.k !== a.k)) stopWords();
  const src = a.item.video !== undefined ? 'video' : a.item.clip !== undefined ? 'picture' : 'rite';
  if (srcWant && srcWant !== 'video') srcWant = null;
  for (const r of document.querySelectorAll('input[name=alertsrc]')) r.checked = r.value === (srcWant || src);
  $('vidform').hidden = (srcWant || src) !== 'video';
  $('vidnote').textContent = `The video is made ${a.b.w >> 1} x ${a.b.h >> 1} pixels (the block halved; drawn 2x), cropped to the block's shape, 12 frames a second, its own 16 colours.`;
  if (!$('vidname').value && a.item.video === undefined) $('vidname').value = 'alert';
  $('wordsbox').hidden = src !== 'video';
  const w = ed.wordsOf(sel, a.k), on = !w.err && w.lines.length > 0;
  $('wordson').checked = on;
  $('wordsedit').disabled = !on;
  $('wordsedit').setAttribute('aria-pressed', String(!!wordsOverlay));
  $('wordsedit').textContent = wordsOverlay ? 'Done moving the lines' : 'Move the lines on the stage';
  const tb = $('wordlines'); tb.replaceChildren();
  if (on) {
    const fonts = listed(parsed('theme.json'), 'fonts');
    const head = el('tr'); head.append(el('th', '', 'Line'), el('th', '', 'Font'), el('th', '', 'Plate')); tb.append(head);
    for (const line of ALERT_LINES) {
      const l = w.lines.find((x) => x.line === line);
      if (!l) continue;
      const tr = el('tr'), fs = el('select'), pl = el('input');
      fs.setAttribute('aria-label', `${line}: font`);
      for (const n of ['', ...fonts]) { const o = el('option', '', n || '5x7'); o.value = n; fs.append(o); }
      if (l.font && !fonts.includes(l.font)) { const o = el('option', '', l.font); o.value = l.font; fs.append(o); }
      fs.value = l.font; fs.disabled = line === 'eye'; if (line === 'eye') fs.title = 'The eye is a rune: it takes no font';
      fs.addEventListener('change', () => alertEdit(() => ed.setWordFont(sel, a.k, line, fs.value), fs.value ? `${line} is drawn in ${fs.value}.` : `${line} is drawn in the 5x7.`));
      pl.type = 'checkbox'; pl.checked = l.plate; pl.setAttribute('aria-label', `${line}: a dark plate behind it`);
      pl.addEventListener('change', () => alertEdit(() => ed.setWordPlate(sel, a.k, line, pl.checked)));
      const td = (x) => { const c = el('td'); c.append(x); return c; };
      tr.append(el('td', '', line), td(fs), td(pl)); tb.append(tr);
    }
  }
  if (wordsOverlay) wordsOverlay.render();
}
function chooseSource(v) {
  const a = selectedAlert();
  if (!a) return;
  const LAYER2 = { video: undefined, in: undefined, in_ms: undefined, out: undefined, out_ms: undefined, words: undefined };
  if (v === 'rite') { srcWant = null; alertEdit(() => ed.setKeys(sel, a.k, { clip: undefined, ...LAYER2 }), 'The alert plays a built-in rite.'); return; }
  if (v === 'picture') {
    const art = listed(parsed('theme.json'), 'art');
    srcWant = null;
    if (!art.length) { alertMsg('Add a picture under Pictures & fonts first (it must fit inside the block).'); buildAlertCard(); return; }
    alertEdit(() => ed.setKeys(sel, a.k, { rite: undefined, ...LAYER2, clip: a.item.clip || art[0] }), `The alert plays the picture ${a.item.clip || art[0]}; pick another under Picture instead of an animation.`);
    return;
  }
  srcWant = 'video';                                 // a video: one the theme has that fits, else the converter below
  const vids = listed(parsed('theme.json'), 'videos');
  for (const n of vids) {
    const r = ed.setKeys(sel, a.k, { rite: undefined, clip: undefined, video: n });
    if (r.ok) { srcWant = null; alertMsg(`The alert plays the video ${n}.`); if (r.changed) { forceJson = true; refresh(); } return; }
  }
  alertMsg(vids.length ? 'No video of the theme is this block\'s size: convert one below.' : 'Convert a GIF or a video below.');
  buildAlertCard();
}
async function addVideo() {
  const a = selectedAlert(), f = $('vidfile').files[0], name = $('vidname').value.trim();
  if (!a) return;
  if (!f) { alertMsg('Choose a GIF or a video first.'); return; }
  if (!NAME_RULE.test(name)) { alertMsg('The name is 1 to 19 characters from a-z, 0-9, _ and -.'); return; }
  const w = a.b.w >> 1, h = a.b.h >> 1, mine = ed, k = a.k, scr = sel;
  try {
    let left = CAPS.videoAll, cut = '';
    for (const [p, v] of ed.files()) if (/^video\/[^/]+$/.test(p) && p !== `video/${name}.vid`) left -= v.size;
    const bytes = await videoBytes(f, w, h, (t) => alertMsg(t), left, (n) => { cut = ` It was shortened to ${n} frames (${(n / 12).toFixed(1)} s) to fit the theme's video room.`; });
    if (ed !== mine || sel !== scr) { alertMsg('The theme changed while converting; not added.'); return; }
    const r1 = ed.addAsset(`video/${name}.vid`, bytes);
    if (!r1.ok) { alertMsg(r1.reason); return; }
    const r2 = ed.setKeys(scr, k, { rite: undefined, clip: undefined, video: `${name}.vid` });
    srcWant = null;
    forceJson = true; refresh();
    alertMsg(r2.ok ? `Added video/${name}.vid (${w} x ${h}, ${bytes.length} bytes); the alert plays it.${cut}` : `Added video/${name}.vid, but the block did not take it: ${r2.reason}`);
  } catch (e) { alertMsg(`Could not use that file: ${e.message}`); }
}
function wordsOn(on) {
  const a = selectedAlert();
  if (!a) return;
  if (!on) { if (wordsOverlay) stopWords(); alertEdit(() => ed.setKey(sel, a.k, 'words', undefined), 'The words use the built-in layout.'); return; }
  const w = defaultWords(a.item.rect, (l) => v2.lineMin(l, -1));
  alertEdit(() => ed.setKey(sel, a.k, 'words', w), 'Each line has a place of its own: move them on the stage.');
}
// The lines as the canvas's blocks (attach() reuses the text block's handles): x, y on the stage; a drag is one edit.
function wordsAdapter(scr, k) {
  const lines = () => { const w = ed.wordsOf(scr, k); return w.err ? [] : w.lines; };
  const no = (reason) => () => ({ ok: false, reason, changed: false });
  return {
    blocks: () => lines().map((l, i) => ({ x: l.rect[0], y: l.rect[1], w: l.rect[2], h: l.rect[3], label: l.line, group: -1, locked: false, item: i, child: -1 })),
    setRect: (_, i, rect) => { const l = lines()[i]; if (!l) return { ok: false, reason: 'no such line' }; wordsLine = l; return ed.setWordRect(scr, k, l.line, rect); },
    move: no('the lines have no order'), remove: no('all five lines are needed (a missing line would hide a safety word)'), duplicate: no('each line is there once'),
    beginDrag: () => ed.beginDrag(), endDrag: () => ed.endDrag(), abortDrag: () => ed.abortDrag(),
  };
}
function lineMinText() {                             // the loader's minimum for the line being dragged (wasm lineMin, its font)
  const l = wordsLine;
  if (!l) return '';
  const fi = l.font ? listed(parsed('theme.json'), 'fonts').indexOf(l.font) : -1, m = v2.lineMin(l.line, fi);
  return m ? `${l.line}: at least ${m.w} x ${m.h} px${l.font ? ` in ${l.font}` : ''}.` : '';
}
function startWords() {
  const a = selectedAlert();
  if (!a || wordsOverlay) return;
  stopFire();
  const when = a.item.when;
  wordsLevel = when === 'scan.alert.low' ? 0 : when === 'scan.alert.med' ? 1 : 2;
  wordsFor = { screen: sel, k: a.k }; wordsLine = null;
  $('overlay').hidden = true; $('wordshost').hidden = false;
  wordsOverlay = attach($('wordshost'), $('view'), wordsAdapter(sel, a.k), {
    screen: () => sel, frame: () => drawFrame(), refresh: () => refresh(),
    status: (t) => { $('editstatus').textContent = [t, lineMinText()].filter(Boolean).join(' '); },
    changed: () => { const c = wordsOverlay && wordsOverlay.selected(); if (c) { wordsLine = ed.wordsOf(sel, a.k).lines[c.k] || null; $('editstatus').textContent = lineMinText(); } },
  });
  $('editstatus').textContent = 'Drag a line to move it, its handles to resize it. Done puts the blocks back.';
  drawFrame(); buildAlertCard();
}
function stopWords() {
  if (!wordsOverlay) return;
  wordsOverlay.destroy(); wordsOverlay = null; wordsFor = null; wordsLine = null;
  $('wordshost').hidden = true; $('overlay').hidden = false;
  if (theme) drawFrame();
  if (!$('alertcard').hidden) { $('wordsedit').setAttribute('aria-pressed', 'false'); $('wordsedit').textContent = 'Move the lines on the stage'; }
}
function wireAlertCard() {
  for (const r of document.querySelectorAll('input[name=alertsrc]')) r.addEventListener('change', () => { if (r.checked) chooseSource(r.value); });
  $('vidadd').addEventListener('click', addVideo);
  $('vidfile').addEventListener('change', () => { const f = $('vidfile').files[0]; if (f) $('vidname').value = suggestName(f.name) || 'alert'; });
  $('wordson').addEventListener('change', () => wordsOn($('wordson').checked));
  $('wordsedit').addEventListener('click', () => { if (wordsOverlay) stopWords(); else startWords(); buildAlertCard(); });
  $('replayalert').addEventListener('click', () => { playFire(); });
}

// ---- pictures and fonts ----
const assetMsg = (t) => { $('assetstatus').textContent = t; };
function selectedPicture() {                         // the selected picture block's {w, h}, or null
  const s = overlay && overlay.selected(), b = s && ed ? ed.blocks(sel)[s.k] : null;
  const at = b && !b.locked ? srcOf(b) : null;
  const item = at ? itemOf(parsed(at.path), at.b) : null;
  return item && item.type === 'picture' ? { w: b.w, h: b.h } : null;
}
function buildAssets() {
  renderAssetList($('assetlist'), parsed('theme.json'), ed.files(), (path) => {
    const r = ed.removeAsset(path);
    if (!r.ok) { assetMsg(r.reason); return; }
    assetMsg(`Removed ${path}.`); overlay.select(null); forceJson = true; refresh();
  });
  const p = selectedPicture();
  $('picsizebox').hidden = !!p;
  $('picnote').textContent = p ? `The picture will be ${p.w} x ${p.h} pixels, the size of the selected picture block.` : 'Select a picture block to import at its size, or type the size here.';
}
async function addPicture() {
  const f = $('picfile').files[0], name = $('picname').value.trim();
  if (!ed) return;
  if (!f) { assetMsg('Choose a PNG or GIF first.'); return; }
  if (!NAME_RULE.test(name)) { assetMsg('The name is 1 to 19 characters from a-z, 0-9, _ and -.'); return; }
  const p = selectedPicture(), w = p ? p.w : Math.round(+$('picw').value), h = p ? p.h : Math.round(+$('pich').value);
  if (!(w >= 1 && h >= 1 && w <= 480 && h <= 320)) { assetMsg('A picture is 1x1 to 480x320 pixels.'); return; }
  assetMsg('Converting...');
  try {
    const mine = ed, bytes = await pictureBytes(f, w, h);
    if (ed !== mine) { assetMsg('The theme changed while converting; not added.'); return; }
    const r = ed.addAsset(`art/${name}.art`, bytes);
    if (!r.ok) { assetMsg(r.reason); return; }
    assetMsg(r.changed ? `Added art/${name}.art (${w} x ${h}).` : 'No change.');
    if (r.changed) { overlay.select(null); forceJson = true; refresh(); }
  } catch (e) { assetMsg(`Could not read that picture: ${e.message}`); }
}
async function addFont() {
  const f = $('fntfile').files[0], name = $('fntname').value.trim(), px = Math.round(+$('fntpx').value);
  if (!ed) return;
  if (!f) { assetMsg('Choose a BDF, TTF or OTF file first.'); return; }
  if (!NAME_RULE.test(name)) { assetMsg('The name is 1 to 19 characters from a-z, 0-9, _ and -.'); return; }
  if (!/\.bdf$/i.test(f.name) && !(px >= 6 && px <= 32)) { assetMsg('The pixel size is 6 to 32.'); return; }
  assetMsg('Converting...');
  try {
    const mine = ed, bytes = await fontBytes(f, px);
    if (ed !== mine) { assetMsg('The theme changed while converting; not added.'); return; }
    const r = ed.addAsset(`fonts/${name}.fnt`, bytes);
    if (!r.ok) { assetMsg(r.reason); return; }
    assetMsg(r.changed ? `Added fonts/${name}.fnt. Only share fonts you have the right to share.` : 'No change.');
    if (r.changed) { overlay.select(null); forceJson = true; refresh(); }
  } catch (e) { assetMsg(`Could not read that font: ${e.message}`); }
}

// Autosave state in plain sight: a failing store is said, and the save a different theme replaced can be brought back.
function saveStatus() {
  $('savestatus').textContent = autosave && autosave.lastError ? `Autosave is not working: ${autosave.lastError}. Download your theme to keep it.` : '';
  if (autosave) autosave.previous().then((p) => { $('prevsave').hidden = !p; });
}

function refresh() {                                 // after an edit: everything that depends on the theme
  leaveTry();
  if (ed && autosave) autosave.schedule(ed.files());
  theme = ed.result;
  if (sel >= theme.screens.length) sel = Math.max(0, theme.start);
  report(theme); buildList(); drawSelected(); updateTools(); showJson(forceJson); forceJson = false;
}
let forceJson = false;

const hooks = {
  screen: () => sel,
  shown: () => (mode() && v2 ? v2.shown(sel, palette(), mode()) : []),
  frame: () => drawFrame(),
  refresh: () => refresh(),
  status: (t) => { $('editstatus').textContent = t; },
  changed: () => { const s = overlay && overlay.selected(), k = s ? s.k : null; if (k !== null && k !== lastSelK) showRight('props'); lastSelK = k; updateTools(); },
  beforeSelect: () => flushPanel(),
};

function stopEditing() {
  leaveTry(); dropRow(); stopWords(); stopFire();
  if (overlay) { overlay.destroy(); overlay = null; }
  ed = null; $('editstatus').textContent = '';
}

function show(entries, extraIgnored) {
  leaveTry();
  if (jsonDirty() && !confirm('The JSON box has text you have not applied. Drop it and open the other theme?')) { $('jstatus').textContent = 'Kept your text; the other theme was not opened.'; return false; }
  if (ed) $('jtext').value = jBase;                  // dropped with the user's say-so: the reload below is not a second question
  $('restored').hidden = true;                       // the banner is about the theme that was restored, not this one
  const { files, ignored } = themeFiles(entries);
  showIgnored([...extraIgnored, ...ignored]);
  stopEditing();
  const e = createEditor(files, v2);                // the loader decides; the page only reports
  const r = e.result;
  heading('');
  showProblems(r);
  if (!r.drawable) {
    verdict(`Refused: ${r.why}`, 'bad');
    theme = null; buildChecks(); $('stage').hidden = true; return false;
  }
  ed = e; theme = r; bgFor = null; sel = Math.max(0, r.start);     // refused but drawable: look at it and fix it; nothing is enabled by this
  $('stage').hidden = false;
  overlay = attach($('host'), $('view'), ed, hooks);
  report(r); buildList(); drawSelected(); updateTools(); showJson(true);
  return true;                                       // the editor now holds this theme
}

let gen = 0;                                         // load counter: a slower earlier load never overwrites a newer one
async function guard(fn) {
  const mine = ++gen;
  shareInfo.reset();                                 // any load forgets the gallery theme; openFromLink sets it again after show()
  leaveTry();
  showIgnored([]); heading(''); showProblems(null);
  try { await fn(() => mine === gen); } catch (e) {
    if (mine !== gen) return;
    stopEditing(); theme = null; buildChecks(); $('stage').hidden = true; heading(''); showProblems(null); verdict(`Could not read it: ${e.message}`, 'bad');
  }
}

async function fromFolder(list, current) {
  const byPath = new Map(list.map((f) => [f.webkitRelativePath || f.name, f]));
  const { entries, ignored } = await readSelected([...byPath.keys()], async (p) => {
    const f = byPath.get(p);                         // only theme files get here; each read is capped
    return { bytes: new Uint8Array(await f.slice(0, capFor(p)).arrayBuffer()), size: f.size };
  });
  if (current()) show(entries, ignored);
}

async function fromZip(file, current) {
  const { entries, ignored } = await readZip(new Uint8Array(await file.arrayBuffer()));
  if (current()) show(entries, ignored);
}

// Save the theme's zip through the browser; -> the folder name used ('' when the theme is not ready). Download and Share both use it.
function saveZip() {
  if (!ed || !downloadGate(ed.result, statuses()).ok) return '';
  const name = (theme.name || 'theme').replace(/[^A-Za-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'theme';
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([ed.toZip()], { type: 'application/zip' }));
  a.download = `${name}.zip`;
  document.body.append(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  return name;
}
const download = () => { saveZip(); };

// Share: save the same zip, then open the community repository's submission form filled in. The page cannot attach the zip;
// the person drags it in. basedOn and galleryName are set when a gallery theme is opened (kept here, '' until then).
const shareInfo = createShareInfo();
function share() {
  const m = $('sharemsg');
  if (!ed || !v2ShareState(downloadGate(ed.result, statuses()), theme.name, shareInfo.galleryName).enabled) return;
  const warn = v2ShareState({ ok: true }, theme.name, shareInfo.galleryName).warn;
  if (warn) { m.className = 'msg tiny warn'; m.textContent = warn; return; }
  let folder;
  try { folder = saveZip(); } catch (e) { m.className = 'msg tiny err'; m.textContent = 'Could not make the zip: ' + e.message; return; }
  window.open(shareUrl({ name: theme.name, author: theme.author }, shareInfo.basedOn, palette()), '_blank', 'noopener');
  m.className = 'msg tiny';
  m.textContent = 'Saved ' + folder + '.zip. The submission form should have opened in a new tab: drag the zip into it, tick the boxes and submit. If no tab opened, allow pop-ups for this page and press Share again.';
}

// Install over USB (v2install.js): the exact files the strict loader accepted, to /themes/<folder>/, then /themes/v2.txt.
// DESIGN RULE (security review): the page sends only what v2install.js isAllowedV2 lets through (a listing, SDPUT of
// theme files and v2.txt, D, END, ABORT). The device's delete, remove-folder and restart commands are never sent.
// Device output is untrusted text: it reaches the page through textContent only.
const inst = { port: null, link: null, busy: false, ac: null, answer: null, declined: false, unplugged: false };
const NO_SERIAL = 'Install over USB needs desktop Chrome or Edge (Web Serial). This browser has none (Firefox, Safari and phones do not): download the zip and copy it to the card instead.';
const instSay = (t) => { $('inststatus').textContent = t; };
function updateInstall() {
  const serial = usbSupported();
  const g = ed ? installGate(ed.result, serial, statuses(), ed.files()) : { ok: false, reason: '' };
  $('install').disabled = inst.busy || !g.ok;
  $('instnote').textContent = serial ? (g.reason ? `Install is off: ${g.reason}` : '') : NO_SERIAL;
  $('instgo').disabled = inst.busy; $('instfolder').disabled = inst.busy;
  $('instcancel').hidden = !inst.busy;
  $('instrelease').hidden = !inst.link || inst.busy;
}
async function releasePort(why) {
  const link = inst.link;
  inst.link = null; inst.port = null;
  if (link) { try { await link.close(); } catch { /* closed already */ } }
  if (why) instSay(why);
  updateInstall();
}
function askOverwrite(q) {                           // -> Promise<boolean>; the Cancel button aborts the install instead
  $('instasktext').textContent = `/themes/${q.folder} is already on the card. Installing writes this theme's files over it. Old files the new theme does not use stay on the card (this page cannot delete) and are ignored: the board reads only what theme.json lists. Replace it, or pick another folder name?`;
  $('instask').hidden = false;
  return new Promise((resolve) => { inst.answer = (yes) => { inst.answer = null; $('instask').hidden = true; resolve(yes); }; });
}
function openInstall() {
  if (!ed || !canInstall(ed.result, usbSupported(), statuses(), ed.files())) return;
  const box = $('instbox');
  box.hidden = !box.hidden;
  if (!box.hidden && !$('instfolder').value) $('instfolder').value = defaultFolder(theme && theme.name);
}
async function runInstall() {
  if (inst.busy || !ed) return;
  leaveTry(); flushPanel();
  const gate = installGate(ed.result, usbSupported(), statuses(), ed.files());
  if (!gate.ok) { instSay(gate.reason ? `This theme cannot be installed: ${gate.reason}` : 'The theme is not ready to install: see the checks.'); return; }
  const folder = $('instfolder').value.trim();
  if (!folderOk(folder)) { instSay('The folder name must be 1-31 letters, digits, - or _, and not a DOS device name (CON, NUL, COM1...).'); $('instfolder').focus(); return; }
  const files = new Map(ed.files());                 // the exact bytes the strict loader accepted; later edits do not reach this install
  try { planV2Install(folder, files); } catch (e) { instSay(`This theme cannot be installed: ${(e && e.message) || e}`); return; }   // before the board is touched
  inst.busy = true; inst.ac = new AbortController(); inst.declined = false; inst.unplugged = false; updateInstall();
  try {
    const fresh = !inst.link;                        // opening the port restarts the board (docs/lessons.md #8): the first install waits out its boot
    if (fresh) {
      let port;
      try { port = await navigator.serial.requestPort({ filters: [ESP_NATIVE_USB] }); } catch (e) {
        instSay(e && e.name === 'NotFoundError' ? 'No port chosen.' : `Could not choose a port: ${(e && e.message) || e}`); return;
      }
      try { await port.open({ baudRate: BAUD, dataBits: 8, stopBits: 1, parity: 'none', flowControl: 'none' }); } catch (e) {
        instSay(e && e.name === 'NetworkError' ? 'Could not open the port: another program (a serial monitor?) has it open. Close it and try again.' : `Could not open the port: ${(e && e.message) || e}`); return;
      }
      try { await port.setSignals({ dataTerminalReady: false, requestToSend: false }); } catch { /* the board may reset; the install waits for it */ }
      inst.port = port; inst.link = wrapWebSerial(port);
    }
    instSay('Waiting for the board to be ready (opening the port may restart it)...');
    await installV2(inst.link, files, {
      folder, signal: inst.ac.signal, decide: askOverwrite, timeouts: fresh ? { settle: 12000 } : undefined,
      onProgress: (p) => {
        if (p.phase === 'list') instSay('Reading the folder list of /themes on the card...');
        else if (p.phase === 'upload') instSay(`File ${p.n} of ${p.of}: ${p.file} (${p.fileSent} of ${p.fileSize} bytes; ${p.sent} of ${p.total} in all)`);
      },
    });
    instSay('Installed. Restart the board (reset button or unplug) to use it.');
  } catch (e) {
    if (inst.declined) { instSay('Not installed. Type another folder name and press Install.'); $('instfolder').focus(); }
    else if (inst.unplugged) instSay('The board was unplugged or restarted during the install; the port is closed. The theme was not selected: press Install again.');
    else if (e instanceof Cancelled) instSay('Cancelled. Files already sent stay on the card; the theme was not selected.');
    else instSay(installFailNote(e, { folder }));
  } finally {
    if (inst.answer) inst.answer(false);
    inst.busy = false; inst.ac = null; updateInstall();
  }
}
function setupInstall() {
  $('install').addEventListener('click', openInstall);
  $('instgo').addEventListener('click', runInstall);
  $('instfolder').addEventListener('keydown', (e) => { if (e.key === 'Enter') runInstall(); });
  $('instcancel').addEventListener('click', () => { if (inst.ac) inst.ac.abort(); if (inst.answer) inst.answer(false); });
  $('instyes').addEventListener('click', () => { if (inst.answer) inst.answer(true); });
  $('instno').addEventListener('click', () => { if (inst.answer) { inst.declined = true; inst.answer(false); } });
  $('instrelease').addEventListener('click', () => { if (!inst.busy) releasePort('Port released.'); });
  if (usbSupported()) {
    navigator.serial.addEventListener('disconnect', (e) => {
      if (inst.port && e.target === inst.port) { inst.unplugged = inst.busy; if (inst.ac) inst.ac.abort(); releasePort('The board was unplugged or restarted; the port is closed.'); }
    });
  }
  updateInstall();
}

// Edit / Try it. Try it runs the device's own touch loop on the loaded theme; editing is switched off meanwhile.
let tryImg = null, tryKept = null;
function drawTryFrame(f) {                           // RGB565 -> the canvas
  const g = $('view').getContext('2d');
  if (!tryImg) tryImg = g.createImageData(480, 320);
  const d = tryImg.data;
  for (let i = 0, j = 0; i < f.length; i++, j += 4) {
    const p = f[i], r = (p >> 11) & 31, gr = (p >> 5) & 63, b = p & 31;
    d[j] = (r << 3) | (r >> 2); d[j + 1] = (gr << 2) | (gr >> 4); d[j + 2] = (b << 3) | (b >> 2); d[j + 3] = 255;
  }
  g.putImageData(tryImg, 0, 0);
}
function tryState(s) {
  const on = s.running;
  document.body.classList.toggle('trying', on);
  $('modeedit').setAttribute('aria-pressed', String(!on)); $('modetry').setAttribute('aria-pressed', String(on));
  $('trystrip').hidden = !on;
  for (const c of document.querySelectorAll('.wscol, .tools')) c.inert = on;
  for (const id of ['palette', 'mode', 'firealert', 'replayalert', 'viewscreen', 'viewmap']) $(id).disabled = on;
  if (on) {
    const sc = theme && theme.screens[s.screenId];
    $('tryscreen').textContent = sc ? sc.id : '';
    $('tryback').hidden = !s.canBack;
    $('tryfirewrap').hidden = !(sc && v2.modes(s.screenId).includes('scan.alert')); $('tryfire').value = s.alert;
    $('tryreplay').hidden = !s.replay || $('tryfirewrap').hidden;
    $('trypal').textContent = $('palette').selectedOptions[0] ? $('palette').selectedOptions[0].textContent : '';
    $('trynote').textContent = s.note ? `On the board this would: ${s.note}` : '';
  } else if (theme && v2) {                          // back to what was shown before Try it began
    const k = tryKept; tryKept = null;
    if (k && k.map) showView(true); else drawFrame();
    if (k && k.ed === ed && k.sel === sel && k.k !== null && overlay && ed.blocks(sel)[k.k]) overlay.select(k.k);
  }
}
function leaveTry() { if (tryMode) tryMode.stop(); }
function enterTry() {
  if (!tryMode || !theme || !ed || tryMode.running() || inst.busy) return;
  flushPanel(); stopWords(); stopFire();
  const cur = overlay && overlay.selected();
  tryKept = { map: mapShown, ed, sel, k: cur ? cur.k : null };
  if (mapShown) showView(false);
  if (overlay) overlay.select(null);
  if (!tryMode.start(palette())) { tryKept = null; $('editstatus').textContent = 'Try it could not start: the theme is not complete enough to run.'; }
}
function setupTry() {
  tryMode = createTryIt({ tryit: v2.tryit, draw: drawTryFrame, onState: tryState, raf: (f) => requestAnimationFrame(f), caf: (i) => cancelAnimationFrame(i), now: () => performance.now(), doc: document,
    timing: (lv) => { const s = v2.tryit.screen(); return s >= 0 ? v2.alertTiming(s, lv) : null; } });
  const c = $('view');
  const at = (e) => { const r = c.getBoundingClientRect(); return [Math.round((e.clientX - r.left) * 480 / r.width), Math.round((e.clientY - r.top) * 320 / r.height)]; };   // tryit.js clamps to the panel
  const send = (type) => (e) => { if (!tryMode.running()) return; if (type === 'down' && e.button !== 0) return; e.preventDefault(); if (type === 'down') { try { c.setPointerCapture(e.pointerId); } catch {} } tryMode.pointer(type, ...at(e)); };
  c.addEventListener('pointerdown', send('down')); c.addEventListener('pointermove', send('move'));
  c.addEventListener('pointerup', send('up')); c.addEventListener('pointercancel', send('cancel'));
  c.addEventListener('lostpointercapture', () => tryMode.pointer('release')); addEventListener('blur', () => tryMode.pointer('release'));
  c.addEventListener('contextmenu', (e) => { if (tryMode.running()) e.preventDefault(); });
  $('modeedit').addEventListener('click', leaveTry); $('modetry').addEventListener('click', enterTry);
  $('tryback').addEventListener('click', () => tryMode.back()); $('tryrestart').addEventListener('click', () => tryMode.restart());
  $('tryfire').addEventListener('change', () => tryMode.alert($('tryfire').value));
  $('tryreplay').addEventListener('click', () => tryMode.replay());
}

// ?theme=<folder> (the only thing read from the URL): fetch that theme from the community site and open it. The fetch and the
// checks come first and touch only the status line, so a failure leaves the editor (and a restored draft) as it was. A draft
// restored at boot is kept as Previous save before the gallery theme replaces it, and only if the person agrees.
// The link is dropped from the address afterwards, so a reload restores the work instead of fetching the theme again.
async function openFromLink(restored) {
  const params = new URLSearchParams(location.search);
  const folder = params.get('theme');
  if (folder === null) return;
  params.delete('theme');
  const q = params.toString();
  try { history.replaceState(null, '', location.pathname + (q ? '?' + q : '') + location.hash); } catch { /* the address stays; harmless */ }
  const mine = gen;
  const r = await loadGalleryTheme(THEMES_SITE, folder);
  if (mine !== gen) return;                          // the person opened something else meanwhile
  if (!r.ok) { verdict(`Could not open the gallery theme ${folder}: ${r.why}.`, 'bad'); return; }
  if (restored) {
    if (!confirm(`Open the gallery theme ${r.entry.name || folder}? Your restored draft stays in Previous save.`)) return;
    await autosave.keepCurrent();
    saveStatus();
  }
  await guard(async (current) => {
    if (!current()) return;
    $('palette').value = String(r.entry.palette);
    shareInfo.fromGallery(folder, r.entry);          // before show(): it enables Share from these
    if (!show(r.files, [])) shareInfo.reset();       // declined or refused: the editor still holds something else
  });
}

async function boot() {
  showLeft = initTabs($('tabs-left').parentElement); showRight = initTabs($('tabs-right').parentElement);
  const opts = { onWrite: () => saveStatus() };
  try { autosave = typeof indexedDB === 'undefined' ? createAutosave(memoryStore(), { ...opts, prev: memoryStore() })
    : createAutosave(idbStore('umbravox-designer-v2'), { ...opts, prev: idbStore('umbravox-designer-v2', 'previous') }); } catch { autosave = createAutosave(memoryStore(), { ...opts, prev: memoryStore() }); }
  // A save still waiting for its delay is written when the tab is hidden or closed, so the last second of work is kept.
  addEventListener('pagehide', () => autosave.flushNow());
  document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'hidden') autosave.flushNow(); });
  const factory = (await import(new URL('../../wasm/uv_preview.js', import.meta.url).href)).default;
  v2 = createV2(await factory());
  setupTry(); setupInstall();
  const sel_ = $('palette');
  v2.palettes().forEach((n, i) => { const o = el('option', '', n); o.value = i; sel_.append(o); });
  $('mode').addEventListener('change', () => { syncFire(v2.modes(sel)); if (theme) { drawFrame(); if (overlay) overlay.render(); } });
  $('firealert').addEventListener('change', fireAlertEdit);
  sel_.addEventListener('change', () => { if (theme) { buildList(); drawSelected(); updateTools(); } });
  $('builtin').addEventListener('click', () => guard(async (current) => { const m = await fetchBuiltin(new URL('../builtin/', import.meta.url).href); if (current()) show(m, []); }));
  $('blank').addEventListener('click', () => guard(async (current) => { const m = await fetchBuiltin(new URL('../blank/', import.meta.url).href); if (current()) show(m, []); }));
  $('example').addEventListener('click', () => guard(async (current) => { const m = await fetchBuiltin(new URL('../example/', import.meta.url).href); if (current()) show(m, []); }));
  // A gallery theme (docs/v2/examples/<folder>, copied to v2/gallery/) opens under the palette it was made for; the picker
  // goes back to "pick..." so the same theme can be opened again.
  $('gallery').addEventListener('change', () => {
    const o = $('gallery').selectedOptions[0], folder = $('gallery').value;
    $('gallery').value = '';
    if (!folder) return;
    guard(async (current) => {
      const m = await fetchBuiltin(new URL(`../gallery/${folder}/`, import.meta.url).href);
      if (!current()) return;
      const pal = $('palette');
      if ([...pal.options].some((x) => x.value === o.dataset.palette)) pal.value = o.dataset.palette;
      show(m, []);
    });
  });
  $('folder').addEventListener('change', (e) => { const l = [...e.target.files]; e.target.value = ''; guard((c) => fromFolder(l, c)); });
  $('zip').addEventListener('change', (e) => { const f = e.target.files[0]; e.target.value = ''; if (f) guard((c) => fromZip(f, c)); });
  wireScreens(); wireSets(); wireAlertCard();
  $('viewscreen').addEventListener('click', () => showView(false));
  $('viewmap').addEventListener('click', () => showView(true));
  $('undo').addEventListener('click', () => { const keep = theme && theme.screens[sel] ? theme.screens[sel].id : null; if (ed && ed.undo()) { overlay.select(null); theme = ed.result; const at = theme.screens.findIndex((x) => x.id === keep); sel = at >= 0 ? at : Math.max(0, theme.start); forceJson = true; refresh(); $('editstatus').textContent = ''; } });
  $('redo').addEventListener('click', () => { const keep = theme && theme.screens[sel] ? theme.screens[sel].id : null; if (ed && ed.redo()) { overlay.select(null); theme = ed.result; const at = theme.screens.findIndex((x) => x.id === keep); sel = at >= 0 ? at : Math.max(0, theme.start); forceJson = true; refresh(); $('editstatus').textContent = ''; } });
  for (const [id, act] of [['forward', 'forward'], ['back', 'back'], ['dup', 'dup'], ['del', 'del']]) $(id).addEventListener('click', () => overlay && overlay.act(act));
  $('download').addEventListener('click', download);
  $('share').addEventListener('click', share);
  $('rowdup').addEventListener('click', () => rowOverlay && rowOverlay.act('dup'));
  $('rowdel').addEventListener('click', () => rowOverlay && rowOverlay.act('del'));
  $('jfile').addEventListener('change', () => {
    if (ed && jsonDirty()) {
      if (!confirm('The JSON box has text you have not applied. Drop it and open the other file?')) { $('jfile').value = jFile; return; }
      $('jtext').value = jBase;
    }
    if (ed) showJson(true);
    $('jstatus').textContent = '';
  });
  $('japply').addEventListener('click', () => {
    if (!ed) return;
    const now = ed.files().get($('jfile').value);
    if (now && $('jfile').value === jFile && dec.decode(now.bytes) !== jBase && !confirm('This file changed since you started typing. Overwrite it with your text?')) {
      $('jstatus').textContent = 'This file changed since you started typing: copy your text, then reload the file.'; return;
    }
    const r = ed.setFile($('jfile').value, $('jtext').value);
    if (!r.ok) { $('jstatus').textContent = r.reason; return; }           // refused: the text stays in the box
    $('jstatus').textContent = r.changed ? 'Applied.' : 'No change.';
    jBase = $('jtext').value; jFile = $('jfile').value;     // the box now matches the file: a reload below is not a drop
    if (r.changed) { overlay.select(null); forceJson = true; refresh(); }
  });
  $('picfile').addEventListener('change', (e) => { const f = e.target.files[0]; if (f && !$('picname').value) $('picname').value = suggestName(f.name); });
  $('fntfile').addEventListener('change', (e) => { const f = e.target.files[0]; if (f && !$('fntname').value) $('fntname').value = suggestName(f.name); });
  $('picadd').addEventListener('click', addPicture);
  $('fntadd').addEventListener('click', addFont);
  $('startover').addEventListener('click', async () => {
    if (!confirm('Throw away the saved work and start again from the built-in theme?')) return;
    await autosave.clear();
    $('restored').hidden = true;
    guard(async (current) => { const m = await fetchBuiltin(new URL('../builtin/', import.meta.url).href); if (current()) show(m, []); });
  });
  $('prevsave').addEventListener('click', async () => {
    const p = await autosave.previous();
    if (!p) { saveStatus(); return; }
    guard(async (current) => { if (current()) show(p.files, []); });
  });
  const saved = await autosave.restore();
  if (saved) {
    show(saved.files, []);                           // show() hides the banner, so it is raised after
    $('restoredtext').textContent = `Restored your work from ${new Date(saved.savedAt).toLocaleString()}.`;
    $('restored').hidden = false;
  } else verdict('Choose a theme above.');
  saveStatus();
  await openFromLink(!!saved);
}

boot().catch((e) => verdict(`The preview engine did not start: ${e.message}`, 'bad'));
