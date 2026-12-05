// Designer 2.0: the checks table (pure, no DOM). One row per screen plus a "Theme" row first when a problem names no screen.
// result: the loader's verdict; meters[i]: bridge meter(i) or null (computed once per refresh); reachable[i]: bridge nav().reachable.
const pct = (v, b) => (typeof v === 'number' && b > 0 ? Math.round((v * 100) / b) : null);
// The meter is an estimate (within about 10 points of the board, docs/v2/format.md), so the table rounds to the nearest 5.
export const meterText = (v) => (v === null || v === undefined ? '-' : `~${Math.round(v / 5) * 5}%`);
const plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;

// The note on a Scan screen that holds no alert block: its alerts draw as the built-in does (the loader's rule 3).
export const alertNote = (isScan, hasAlert) => (isScan && !hasAlert ? 'Alerts use the built-in look on this screen: add an alert block to design them.' : '');

// alerts: bridge alertMeter(i) per screen (null: none); the table shows the worst level against the average-frame budget.
export function checksTable(result, meters, reachable, alerts) {
  const screens = (result && result.screens) || [], problems = (result && result.problems) || [];
  const count = new Map(), rows = [];
  let themeWide = 0;
  for (const p of problems) {
    const i = screens.findIndex((s) => p.file === `screens/${s.id}.json`);
    if (i < 0) themeWide++; else count.set(i, (count.get(i) || 0) + 1);
  }
  if (themeWide) rows.push({ screen: -1, id: 'Theme', kind: 'theme', reachable: true, problems: themeWide, status: '', entryPct: null, avgPct: null, slowPct: null });
  let over = 0;
  screens.forEach((s, i) => {
    const m = (meters && meters[i]) || null;
    if (m && m.status === 'red') over++;
    rows.push({
      screen: i, id: s.id, kind: s.engine >= 0 ? 'device screen' : 'screen', reachable: !reachable || reachable[i] !== false,
      problems: count.get(i) || 0, status: m ? m.status : '',
      entryPct: m ? pct(m.entry, m.budgetEntry) : null, avgPct: m ? pct(m.avg, m.budgetAvg) : null,
      slowPct: m ? pct(m.slow, m.budgetSlow) : null,
      alertPct: alerts && alerts[i] ? pct(alerts[i].worst, alerts[i].budgetAvg || (m && m.budgetAvg)) : null,
    });
  });
  const parts = [];
  if (problems.length) parts.push(plural(problems.length, 'problem') + (result.more ? '+' : ''));
  if (over) parts.push(`${plural(over, 'screen')} over budget`);
  const ready = !!(result && result.ok) && !parts.length;
  return { header: ready ? 'Ready to download and install' : parts.join(', ') || 'Not ready', ready, rows };
}
