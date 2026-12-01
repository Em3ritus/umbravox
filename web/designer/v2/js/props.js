// Designer 2.0 (b2b): the block property table. One entry per key a block of a type may carry, as the device loader
// (ui/v2/loader.cpp, kAllowed) and docs/v2/format.md name them. The panel builds its fields from this; the loader
// still judges every value. Entry: {key, kind, min?, max?, values?, help, sample}. kinds: int, colour, text, enum,
// art, font, source, json. `sample` is a value the loader takes (the tests use it); the panel ignores it.
// `type` and `rect` are not here (the type is fixed; the rect is moved on the canvas).

const e = (key, kind, help, more = {}) => ({ key, kind, help, ...more });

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
export const PROPS = {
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
    e('ink2', 'colour', 'Colour of the second empty-list line (default ink).', { sample: 'dim' }),
    e('scrollbar', 'json', 'A bar when there are more rows than shown: {"x", "w", "track", "thumb"}.', { sample: { x: -6, w: 4 } })],
  // A para takes no on_tap, on_hold, valign, text_y or underline (the loader refuses them; the doc is silent on that).
  para: [...pick('bg', 'frame', 'when'), SOURCE('The firmware text this block draws (e.g. omens.detail).', 'omens.detail'),
    e('line_h', 'int', 'Pixels from one line\'s top to the next, 8 to 64.', { min: 8, max: 64, sample: 12 }),
    e('lines', 'int', 'Lines per page, 1 to 16.', { min: 1, max: 16, sample: 8 }),
    ...only(['align', 'text_x', 'scale', 'ink', 'font'], TEXT_KEYS),
    e('fit', 'json', 'true: each line at the largest scale up to scale that fits; false (default).', { sample: true })],
  map: [INKS('Colours (each optional): panel edge grid ring text dim.', { ring: 'witchHi' })],
  chart: [...pick('when'), INKS('Colours (each optional): panel edge text.', { edge: 'witch' })],
  touchpad: [...pick('when'), INKS('Colours (each optional): edge cross dot.', { cross: 'amber' })],
};
