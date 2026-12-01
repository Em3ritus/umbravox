// Plain tab groups: buttons with role=tab + aria-selected, panels toggled with hidden. Enter/Space come free from <button>.
export function initTabs(root) {
  const tabs = [...root.querySelectorAll('[role=tab]')];
  const show = (name) => {
    for (const t of tabs) {
      const on = t.dataset.tab === name;
      t.setAttribute('aria-selected', String(on));
      const p = document.getElementById(t.getAttribute('aria-controls'));
      if (p) p.hidden = !on;
    }
  };
  for (const t of tabs) t.addEventListener('click', () => show(t.dataset.tab));
  return show;
}
