// The designer opens on a builder chooser (2.0 editor or classic), except when a gallery link
// (?theme=<folder>) asks for a theme: that opens the classic wizard as before.
import { themeParam } from './gallery.js';

export function wantsChooser(search) {
  return themeParam(search) === null;
}
