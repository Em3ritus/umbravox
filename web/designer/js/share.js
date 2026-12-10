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
// The form's palette dropdown option texts, by the designer's palette number.
export const PALETTE_OPTIONS = ['UMBRAVOX', 'BAPH0MAU5', 'COSMIC MUFFIN', 'SLICK'];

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
