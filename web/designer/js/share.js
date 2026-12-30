// Sharing a theme: where the themes repository and its site are, and the link the Share button opens.
// Pure: no DOM, so the tests can assert on strings.

export const THEMES_REPO = 'Em3ritus/umbravox-community-themes';
export const THEMES_SITE = 'https://em3ritus.github.io/umbravox-community-themes/';

// A theme's folder name, the same rule the device applies to a pack folder.
export const FOLDER_RE = /^[A-Za-z0-9_-]{1,31}$/;
// The format-2 file path rule, kept identical to the community repository's zipread.mjs.
export const V2_PATH_RE = /^(theme\.json|(screens|sets)\/[a-z0-9_]{1,15}\.json|art\/[a-z0-9_-]{1,19}\.art|fonts\/[a-z0-9_-]{1,19}\.fnt|video\/[a-z0-9_-]{1,19}\.vid)$/;

// The submission form with its fields filled. The keys are the field ids in the themes repository's
// .github/ISSUE_TEMPLATE/submit-theme.yml. A page cannot attach the zip: the person drags it into the form.
// The form's palette dropdown option texts, by the designer's palette number: every built-in palette, in the device's order
// (ui/palette.h ThemeId). The same list is in the themes repository's scripts/zipread.mjs.
export const PALETTE_OPTIONS = ['UMBRAVOX', 'BAPH0MAU5', 'COSMIC MUFFIN', 'SLICK', 'EMBER', 'SKULD', 'GLACIER', 'OBSIDIAN', 'CYBER', 'ULTRAVIOLET', 'GRIMOIRE'];

export function shareUrl(theme, basedOn = '', palette = null) {
  const name = String((theme && theme.name) || '');
  const q = new URLSearchParams({ template: 'submit-theme.yml', title: 'Theme: ' + name, 'theme-name': name });
  const author = String((theme && theme.author) || '');
  if (author) q.set('author', author);
  if (FOLDER_RE.test(String(basedOn))) q.set('based-on', String(basedOn));
  if (Number.isInteger(palette) && palette >= 0 && palette < PALETTE_OPTIONS.length) q.set('palette', PALETTE_OPTIONS[palette]);
  return 'https://github.com/' + THEMES_REPO + '/issues/new?' + q.toString();
}

// A theme opened from the gallery and shared again must take a new name: the gallery refuses a name it already has.
// -> the warning text, or '' when there is nothing to say.
export function renameWarning(name, galleryName) {
  const a = String(name || '').trim().toUpperCase(), b = String(galleryName || '').trim().toUpperCase();
  return b && a === b ? 'Change the name before sharing: the gallery already has a theme called ' + String(galleryName).trim() + '.' : '';
}

// The gallery index entry for a ?theme= link, checked before anything is fetched: the index is public input.
// -> {ok:true, entry} (entry.palette a built-in palette's number, else 0) or {ok:false, why}.
export function galleryEntry(index, folder) {
  if (!FOLDER_RE.test(String(folder))) return { ok: false, why: 'that is not a theme folder name' };
  const list = index && Array.isArray(index.themes) ? index.themes : null;
  const e = list && list.find((t) => t && t.folder === folder);
  if (!e) return { ok: false, why: 'the gallery does not list it' };
  if (e.format !== 2) return { ok: false, why: 'it is not a 2.0 theme' };
  const files = e.files;
  if (!Array.isArray(files) || files.length > 64) return { ok: false, why: 'its file list is not usable' };
  if (!files.every((p) => typeof p === 'string' && V2_PATH_RE.test(p))) return { ok: false, why: 'its file list has a name that is not allowed' };
  if (!files.includes('theme.json')) return { ok: false, why: 'it has no theme.json' };
  const palette = Number.isInteger(e.palette) && e.palette >= 0 && e.palette < PALETTE_OPTIONS.length ? e.palette : 0;
  return { ok: true, entry: { ...e, palette } };
}

// What the editor remembers about a gallery theme it opened: the folder (for "based on") and the name (for the rename check).
// reset() runs at the start of every load; fromGallery() only after the gallery theme really replaced the editor.
export function createShareInfo() {
  const s = {
    basedOn: '', galleryName: '',
    reset() { s.basedOn = ''; s.galleryName = ''; },
    fromGallery(folder, entry) { s.basedOn = folder; s.galleryName = String((entry && entry.name) || ''); },
  };
  return s;
}
