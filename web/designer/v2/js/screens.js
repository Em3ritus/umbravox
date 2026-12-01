// Designer 2.0: the rows of the screens panel. Pure: no DOM.
// result: the loader's verdict (screens, problems); manifest: the parsed theme.json (start, menu are screen ids).
export function screenRows(result, manifest) {
  const m = manifest && typeof manifest === 'object' ? manifest : {}, problems = (result && result.problems) || [];
  return ((result && result.screens) || []).map((s, i) => ({
    screen: i, id: s.id, plain: !(s.engine >= 0), start: s.id === m.start, menu: s.id === m.menu,
    unreachable: problems.some((p) => p.file === `screens/${s.id}.json` && /cannot be reached/.test(p.reason)),
  }));
}
