// Designer 2.0 (b2b): the block property table. One entry per key a block of a type may carry, as the device loader
// (ui/v2/loader.cpp, kAllowed) and docs/v2/format.md name them. The panel builds its fields from this; the loader
// still judges every value. Entry: {key, kind, min?, max?, values?, help, sample}. kinds: int, colour, text, enum,
// art, font, video, source, json. `slider` (int): the panel adds a slider beside the number. `sample` is a value the loader takes (the tests use it); the panel ignores it.
// The friendly panel adds (at the end of this file, to PROPS): `label` (plain English), `group` ('main' = everyday, 'more'
// = under "More settings") and `form` (a json entry the panel shows as a small form, see panel.js FORMS).
// `type` and `rect` are not here (the type is fixed; the rect is moved on the canvas).

const e = (key, kind, help, more = {}) => ({ key, kind, help, ...more });

// 2.0 alerts, layer 2: an alert block's transitions (ui/alert_fx.h fxFrom: the ten, and cut) and a words value the loader takes
// on the new alert block's rect (newblock.js: [124, 52, 340, 216]; each line inside it, no two overlapping, each at least its
// minimum in the 5x7).
export const FX = ['cut', 'bleed', 'runerain', 'hexdecode', 'cascade', 'sigil', 'tube', 'possession', 'burn', 'invocation', 'gibson'];
const WORDS_SAMPLE = { eye: { rect: [278, 60, 32, 32] }, name: { rect: [132, 100, 300, 24] }, why: { rect: [132, 130, 300, 12] },
  device: { rect: [132, 146, 300, 12], plate: true }, conf: { rect: [132, 162, 300, 20] } };

// bg frame on_tap on_hold when: every block takes them except where PROPS says otherwise (see `common` below).
export const COMMON = [
  e('bg', 'colour', 'Fills the block\'s rect before it draws (a role, #rrggbb or mix:a,b,n/d).', { sample: 'panel' }),
  e('frame', 'json', 'Nine-slice picture over the rect: {"art": file, "slice": [l, t, r, b]}.', { sample: { art: 'a.art', slice: [2, 2, 2, 2] } }),
  e('on_tap', 'text', 'Action on a tap (needs a block of at least 44x44; a list takes open or select).', { sample: 'mark_poi' }),
  e('on_hold', 'text', 'Action on a hold (at most one per screen; 44x44 or more).', { sample: 'mark_poi' }),
  e('when', 'text', 'Show only while this screen mode is on ("mode"), or off ("!mode").', { sample: 'omens.detail' }),
];

// ink font scale fit align text_x valign text_y underline: the text keys of text, value and button blocks.
export const TEXT_KEYS = [
  e('ink', 'colour', 'Text colour (default text).', { sample: 'bright' }),
  e('font', 'font', 'Font: 5x7 (default) or a font listed in the theme.', { sample: 'f.fnt' }),
  e('scale', 'int', 'Text size multiplier, 1 to 4 (default 1).', { min: 1, max: 4, sample: 2 }),
  e('fit', 'int', 'The largest scale up to this (1 to 4) that fits the width minus 8.', { min: 1, max: 4, sample: 2 }),
  e('align', 'enum', 'Where the text sits across the block (default center).', { values: ['left', 'center', 'right'], sample: 'left' }),
  e('text_x', 'int', 'Text left edge from the block\'s left, 0 to 127; overrides align.', { min: 0, max: 127, sample: 4 }),
  e('valign', 'enum', 'Where the text sits down the block (default middle).', { values: ['top', 'middle', 'bottom'], sample: 'top' }),
  e('text_y', 'int', 'Text top from the block\'s top, 0 to 127; overrides valign.', { min: 0, max: 127, sample: 2 }),
  e('underline', 'json', '2 px line: {"y": dy, "ink": colour, "when": "always|on|selected", "x": dx, "w": width}.', { sample: { y: 12, ink: 'red' } }),
];

const only = (keys, list) => keys.map((k) => list.find((x) => x.key === k));
const pick = (...keys) => only(keys, COMMON);

const SOURCE = (help, sample) => e('source', 'source', help, { sample });
const INKS = (help, sample) => e('inks', 'json', help, { sample });

// The entries each type takes, common and text keys included where the loader allows them.
const RAW = {
  text: [...COMMON, e('text', 'text', 'The words (printable ASCII, at most 31 characters).', { sample: 'HELLO' }),
    e('edge', 'colour', 'A 1 px frame in this colour; with blank text it is a frame block.', { sample: 'edge' }), ...TEXT_KEYS],
  value: [...COMMON, SOURCE('The live value this block shows (a source name).', 'mesh.nodes'),
    e('template', 'text', 'Text around the value; {} is the value (default "{}").', { sample: 'N {}' }),
    e('tones', 'json', 'Colours per tone: good warn off on alert (defaults green amber dim bright red).', { sample: { good: 'green' } }),
    e('show', 'enum', 'text (default) or a firmware indicator drawn as v1 draws it.', { values: ['text', 'title', 'battery', 'sd', 'poi', 'rec'], sample: 'text' }),
    e('clip', 'int', 'A value longer than this (4 to 95) shows its first clip-3 characters and "...".', { min: 4, max: 95, sample: 20 }),
    ...TEXT_KEYS],
  picture: [...COMMON, e('art', 'art', 'The picture file (the rect is its exact size; several frames animate).', { sample: 'a.art' })],
  button: [...COMMON, e('label', 'text', 'The button\'s words.', { sample: 'GO' }),
    e('icon', 'enum', 'none (default) or menu (three bars).', { values: ['none', 'menu'], sample: 'menu' }),
    e('pressed', 'json', 'Look while a finger is down: {"bg", "ink", "edge"}.', { sample: { bg: 'edge' } }),
    e('selected', 'json', 'Look while its on_tap opens the current screen: {"bg", "ink", "edge"}.', { sample: { ink: 'bright' } }),
    e('edge', 'colour', 'A 1 px frame in this colour.', { sample: 'edge' }),
    e('disabled', 'json', 'Look while its action can do nothing: {"bg", "ink", "edge"}.', { sample: { ink: 'dim' } }),
    ...TEXT_KEYS],
  group: [...COMMON, e('blocks', 'json', 'The child blocks (rects relative to the group, inside it; no group in a group).', { sample: [] })],
  count: [...COMMON, SOURCE('wifi.count, wifi5.count or ble.count (required).', 'wifi.count'),
    e('label', 'text', 'The tile\'s label (default WIFI, 5 GHZ or BLE).', { sample: 'W' }),
    e('accent', 'colour', 'The tile\'s accent bar (default magenta, ice or green).', { sample: 'amber' })],
  badge: [...COMMON],
  channel: [...COMMON],
  radar: [...COMMON],
  spectrum: [...COMMON],
  // A list takes no on_hold (the loader: "a list cannot have on_hold").
  list: [...pick('bg', 'frame', 'on_tap', 'when'), SOURCE('The firmware list this block draws (e.g. codex.filtered).', 'codex.filtered'),
    e('row_h', 'int', 'Row height, 12 to 160 (44 or more with on_tap).', { min: 12, max: 160, sample: 44 }),
    e('rows', 'json', 'The row cells: up to 12, each {"kind", "rect", ...}.', { sample: [] }),
    e('empty_y', 'int', 'Where the empty-list words sit (top, 0 to 254; default the middle).', { min: 0, max: 254, sample: 20 }),
    e('empty_y2', 'int', 'Top of the second empty-list line (Omens), 0 to 254.', { min: 0, max: 254, sample: 30 }),
    e('ink', 'colour', 'Colour of the empty-list words.', { sample: 'dim' }),
    e('font', 'font', 'A font of the theme for the rows and the empty-list words (a cell can name its own; default the built-in 5x7).', { sample: 'f.fnt' }),
    e('ink2', 'colour', 'Colour of the second empty-list line (default ink).', { sample: 'dim' }),
    e('scrollbar', 'json', 'A bar when there are more rows than shown: {"x", "w", "track", "thumb"}.', { sample: { x: -6, w: 4 } })],
  // A para takes no on_tap, on_hold, valign, text_y or underline (the loader refuses them; docs/v2/format.md says so too).
  para: [...pick('bg', 'frame', 'when'), SOURCE('The firmware text this block draws (e.g. omens.detail).', 'omens.detail'),
    e('line_h', 'int', 'Pixels from one line\'s top to the next, 8 to 64.', { min: 8, max: 64, sample: 12 }),
    e('lines', 'int', 'Lines per page, 1 to 16.', { min: 1, max: 16, sample: 8 }),
    ...only(['align', 'text_x', 'scale', 'ink', 'font'], TEXT_KEYS),
    e('fit', 'json', 'true: each line at the largest scale up to scale that fits; false (default).', { sample: true })],
  map: [INKS('Colours (each optional): panel edge grid ring text dim.', { ring: 'witchHi' })],
  chart: [...pick('when'), INKS('Colours (each optional): panel edge text.', { edge: 'witch' })],
  touchpad: [...pick('when'), INKS('Colours (each optional): edge cross dot.', { cross: 'amber' })],
  // GRIMOIRE: the seal block (scan screen only, square 120 to 300). No bg, frame or taps.
  seal: [...pick('when'), INKS('Colours (each optional): ground bone ember blood ash violet.', { ember: 'liveHi' })],
  // EM3RITUS: a living part. It brings its own colours, place and touch areas.
  em3: [...pick('when'), e('part', 'enum', 'Which part: scan (the daemon), frame (every other screen), web (Nodes), gauge (Detail) or compass (Domain). Each has one place.', { values: ['scan', 'frame', 'web', 'gauge', 'compass'], sample: 'frame' })],
  // 2.0 alerts: the Scan alert takeover. No colour keys and no taps (the firmware dismisses). rite and clip are exclusive (the loader says so).
  alert: [e('when', 'text', 'The alert level this block shows at: scan.alert (any), scan.alert.low, .med or .high; every level needs one.', { sample: 'scan.alert.low' }),
    e('rite', 'enum', 'The animation (default: the theme\'s own choice). Not with a clip.', { values: ['supernova', 'vortex', 'comet', 'lockon', 'ward', 'summon', 'seance', 'sigil'], sample: 'comet' }),
    e('font', 'font', 'A font of the theme for the seance\'s words (default the built-in 5x7). Only with the seance rite.', { sample: 'f.fnt' }),
    e('clip', 'art', 'A picture of the theme played in place of a rite (it must fit inside the rect). Not with a rite.', { sample: 'a.art' }),
    // layer 2: a video (the rect halved, so the rect is even), its in and out transitions and the placed words; all need the video.
    e('video', 'video', 'A video of the theme played in place of a rite, 2x, looping (it is the rect halved). Not with a rite or a clip.', { sample: 'v.vid' }),
    e('in', 'enum', 'How the video appears (default cut). Needs a video.', { values: FX, sample: 'bleed' }),
    e('in_ms', 'int', 'The in\'s length, 100 to 3000 ms (default 1200; cut ignores it).', { min: 100, max: 3000, slider: true, sample: 1500 }),
    e('out', 'enum', 'How the video goes when the alert ends or is dismissed (default cut). Needs a video.', { values: FX, sample: 'gibson' }),
    e('out_ms', 'int', 'The out\'s length, 100 to 3000 ms (default 800; cut ignores it).', { min: 100, max: 3000, slider: true, sample: 900 }),
    e('words', 'json', 'Where each alert line goes: {"eye"|"name"|"why"|"device"|"conf": {"rect": [x, y, w, h], "font"?, "plate"?}}, all five. Needs a video.',
      { sample: WORDS_SAMPLE })],
};

// ---- the friendly layer: labels, everyday groups, sub-forms ----
const LABEL = {
  bg: 'Fill colour', frame: 'Picture frame', on_tap: 'Tap action', on_hold: 'Hold action', when: 'Show only when', ink: 'Text colour', font: 'Font',
  scale: 'Text size', fit: 'Shrink to fit', align: 'Align across', text_x: 'Text left offset', valign: 'Align down', text_y: 'Text top offset',
  underline: 'Underline', text: 'Words', edge: 'Edge colour', source: 'Shows', template: 'Text around the value', tones: 'Colour by state',
  show: 'Indicator', clip: 'Cut long values at', art: 'Picture', label: 'Label', icon: 'Icon', pressed: 'While pressed', selected: 'While current',
  disabled: 'While disabled', blocks: 'Child blocks', accent: 'Accent colour', row_h: 'Row height', rows: 'Row layout', empty_y: 'Empty text top',
  empty_y2: 'Second empty line top', ink2: 'Second line colour', scrollbar: 'Scroll bar', line_h: 'Line spacing', lines: 'Lines per page', inks: 'Colours', part: 'Part',
};
const LABEL_T = { 'alert.when': 'Shows at', 'alert.rite': 'Alert animation', 'alert.clip': 'Picture instead of an animation',
  'alert.video': 'Video instead of an animation', 'alert.in': 'In (how it appears)', 'alert.in_ms': 'In length (ms)', 'alert.out': 'Out (how it goes)',
  'alert.out_ms': 'Out length (ms)', 'alert.words': 'Placed words', 'list.ink': 'Empty-list colour', 'button.label': 'Button words', 'count.label': 'Tile label', 'para.fit': 'Shrink lines to fit' };
const MAIN = {
  text: ['bg', 'on_tap', 'text', 'ink', 'scale', 'align'], value: ['source', 'template', 'ink', 'scale'], picture: ['art', 'on_tap'],
  button: ['label', 'on_tap', 'ink', 'bg', 'edge'], group: ['bg', 'on_tap'], count: ['source', 'label', 'accent'],
  badge: ['bg', 'on_tap'], channel: ['bg', 'on_tap'], radar: ['bg', 'on_tap'], spectrum: ['bg', 'on_tap'],
  list: ['bg', 'on_tap', 'source', 'row_h', 'rows'], para: ['source', 'line_h', 'lines', 'scale', 'ink', 'align'],
  map: ['inks'], chart: ['when', 'inks'], touchpad: ['when', 'inks'], seal: ['when', 'inks'], em3: ['part', 'when'], alert: ['when', 'rite', 'clip', 'video', 'in', 'in_ms', 'out', 'out_ms'],
};
const FORM = { underline: 'underline', pressed: 'look', selected: 'look', disabled: 'look', tones: 'tones', frame: 'frame', scrollbar: 'scrollbar', inks: 'inks' };
export const PROPS = Object.fromEntries(Object.entries(RAW).map(([t, list]) => [t, list.map((x) => ({
  ...x, label: LABEL_T[`${t}.${x.key}`] || LABEL[x.key], group: MAIN[t].includes(x.key) ? 'main' : 'more', ...(x.kind === 'json' && FORM[x.key] ? { form: FORM[x.key] } : {}),
}))]));

// ---- suggestions (an <input list>; any text can still be typed, the loader judges). The tests load each one. ----
const nums = (n) => Array.from({ length: n }, (_, i) => i);
const withK = (pre, n, tails) => nums(n).flatMap((k) => tails.map((t) => `${pre}${k}.${t}`));
export const SUGGEST = {
  source: {
    value: ['gps.fix', 'mesh.nodes', 'bridge.state', 'power.battery', 'sd.state', 'rec.state', 'poi.state', 'theme.title', 'scan.channel', 'wifi.count', 'wifi5.count', 'ble.count',
      'themes.pick', 'themes.active', 'themes.status', 'codex.range', 'codex.total', 'codex.filter', 'echoes.page', 'echoes.drops', 'echoes.count',
      'omens.level', 'omens.detail_page', 'files.status', 'files.range', 'files.delete', 'files.confirm_size', 'selected.name', 'selected.band',
      'mesh.title', 'mesh.hint', 'mesh.line0', 'mesh.enroll', 'domain.header', 'domain.range',
      'detail.name', 'detail.addr', 'detail.band', 'detail.rssi', 'detail.page', 'detail.auth', 'detail.cipher', 'detail.where0', 'detail.where1', 'detail.seen', 'detail.why',
      'detail.threat', ...nums(7).map((k) => `detail.fact${k}`), 'detail.clients.head', 'detail.clients.range', 'detail.clients.drops',
      ...withK('detail.client', 2, ['l0', 'l1', 'l2']),
      ...withK('attune.card', 4, ['title', 'value', 'hint']), ...['title', 'value', 'hint', 'note'].map((t) => `attune.editor.${t}`),
      ...withK('aspect.card', 4, ['title', 'value']), ...['title', 'value', 'note', 'default'].map((t) => `aspect.editor.${t}`), 'aspect.pad.status'],
    count: ['wifi.count', 'wifi5.count', 'ble.count'],
    list: ['codex.filtered', 'echoes.rows', 'omens.rows', 'files.rows', 'domain.rows'],
    para: ['omens.detail', 'files.confirm_name', 'mesh.lines', 'mesh.help'],
  },
  action: ['back', 'menu', 'mark_poi', 'record.start', 'record.stop', 'record.toggle', 'set:bridge=on', 'set:bridge=off', 'set:bridge=toggle', 'open:gps', 'open:power', 'open:bridge',
    'open:fleet', 'open:threat', 'detail:more', 'client:prev', 'client:next', 'filter:wifi', 'filter:wifi5', 'filter:ble', 'filter:located', 'open', 'select', 'page:prev', 'page:next',
    'theme.prev', 'theme.next', 'theme.use', 'alert.test', 'alert.close', 'files.refresh', 'files.delete', 'files.yes', 'files.no',
    'mesh:prev', 'mesh:next', 'mesh:scanning', 'mesh:connection', 'mesh:network', 'mesh:enroll', 'mesh:reset', 'range:-', 'range:+',
    ...nums(5).map((k) => `settings:tab=${k}`), ...nums(4).map((k) => `settings:card=${k}`), 'settings:minus', 'settings:plus', 'settings:default', 'settings:done',
    ...nums(3).map((k) => `display:tab=${k}`), ...nums(4).map((k) => `display:card=${k}`), 'display:minus', 'display:plus', 'display:default', 'display:done'],
};

// The suggestions for one entry of a `type` block. ctx: {screens: [ids in the theme], engine: this screen's engine name or undefined, modes: the screen's modes from the loader}.
export function suggestions(type, entry, ctx = {}) {
  if (type === 'cell') {                             // a row cell: the list's own fields (ctx.rowFields), from the loader
    const f = ctx.rowFields || [];
    if (entry.key === 'field' || entry.key === 'before') return f;
    if (entry.key === 'when') return f.flatMap((x) => [x, '!' + x]);
    return [];
  }
  if (entry.kind === 'source') return SUGGEST.source[type] || [];
  if (entry.key === 'on_tap' || entry.key === 'on_hold') {
    if (type === 'list') return ['open', 'select'];
    return [...SUGGEST.action.filter((a) => a !== 'open' && a !== 'select'), ...(ctx.screens || []).filter((s) => s !== 'detail').map((s) => `go:${s}`)];
  }
  if (entry.key === 'ink' && entry.kind === 'colour') return ctx.engine === 'detail' ? ['band'] : [];   // band: only on the detail screen
  if (entry.key === 'when') return (ctx.modes || []).flatMap((m) => [m, '!' + m]);
  return [];
}

// The keys a list's row cell may carry besides kind and rect (docs/v2/format.md "Lists"); the loader judges which cell
// kind takes which. Same entry form as PROPS.
export const CELL_PROPS = [
  e('field', 'text', 'The row field this cell shows (text and meter cells; required).', { sample: 'name' }),
  e('when', 'text', 'Draw only when this row field is non-empty / true ("!field": empty / false).', { sample: '!hidden' }),
  e('skip_first', 'enum', 'true: not on the first row (for dividers).', { values: ['true', 'false'], bool: true, sample: 'true' }),
  e('ink', 'colour', 'The cell\'s colour (a role, #rrggbb, mix:, or band / conf where the source has them).', { sample: 'bright' }),
  e('off', 'colour', 'A meter\'s unlit bars (default edge).', { sample: 'edge' }),
  e('scale', 'int', 'Text size multiplier, 1 to 4.', { min: 1, max: 4, sample: 2 }),
  e('fit', 'int', 'The largest scale up to this (1 to 4) that fits the cell\'s width.', { min: 1, max: 4, sample: 2 }),
  e('wrap', 'int', 'Wrap to 1 or 2 lines, split at a space.', { min: 1, max: 2, sample: 2 }),
  e('align', 'enum', 'Where the text sits across the cell.', { values: ['left', 'center', 'right'], sample: 'left' }),
  e('before', 'text', 'Another text field: this text ends `gap` px left of where that right-aligned field starts.', { sample: 'size' }),
  e('gap', 'int', 'Pixels between this text and the `before` field, 0 to 32 (default 8).', { min: 0, max: 32, sample: 8 }),
];
