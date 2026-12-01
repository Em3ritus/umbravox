// Designer 2.0 (b2b): pictures and fonts in the page. Browser only (decoding and drawing); the byte formats are the v1
// designer's own (artfmt.js, fontfmt.js) and the editor's addAsset/removeAsset decide whether the loader accepts them.
// Theme text and file names go into the page with textContent only.
import { imageToArt, artToBin, grabGifArt } from '../../js/artfmt.js';
import { encodeFont, parseBdf, rasteriseFont } from '../../js/fontfmt.js';

export const CAPS = { art: 196608, artAll: 393216, font: 12800 };
export const NAME_RULE = /^[a-z0-9_-]{1,19}$/;       // the device's file-name rule, without the extension
const MAX_SRC = 2048;                                // a source picture larger than this (either side) is refused before drawing

// A file name from an uploaded file's name: lower case, other characters to '-', at most 19 characters.
export const suggestName = (fileName) => fileName.replace(/\.[^.]*$/, '').toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '').slice(0, 19);

// A PNG or GIF -> the bytes of an .art file w x h pixels (the rect of the block that shows it).
export async function pictureBytes(file, w, h) {
  const gif = file.type === 'image/gif' || /\.gif$/i.test(file.name);
  let frames, delays = [], sw = w, sh = h;
  if (gif) {
    const g = await grabGifArt(file, { w, h }); frames = g.frames; delays = g.delays;
  } else {
    const bmp = await createImageBitmap(file);
    try {
      if (bmp.width > MAX_SRC || bmp.height > MAX_SRC) throw new Error(`that picture is ${bmp.width}x${bmp.height}; at most ${MAX_SRC} on a side`);
      sw = bmp.width; sh = bmp.height;
      const cv = new OffscreenCanvas(sw, sh), ctx = cv.getContext('2d', { willReadFrequently: true });
      ctx.drawImage(bmp, 0, 0);
      frames = [Uint8ClampedArray.from(ctx.getImageData(0, 0, sw, sh).data)];
    } finally { bmp.close(); }
  }
  let transparent = false;
  for (const f of frames) for (let i = 3; i < f.length && !transparent; i += 4) if (f[i] < 128) transparent = true;
  return artToBin(imageToArt(frames, sw, sh, { w, h, delays, transparent }));
}

// A BDF, or a TTF/OTF drawn at px pixels -> the bytes of a .fnt file.
export async function fontBytes(file, px) {
  if (/\.bdf$/i.test(file.name)) return encodeFont(parseBdf(await file.text()));
  const face = new FontFace(`uv2-upload-${Math.random().toString(36).slice(2)}`, await file.arrayBuffer());
  return encodeFont(await rasteriseFont(face, px));
}

const mk = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

// The list of the theme's pictures and fonts: name, size, a Remove button. `files` is the editor's Map; `theme` the parsed
// theme.json (or null); onRemove(path) returns an Edit and the page shows its reason.
export function renderAssetList(host, theme, files, onRemove) {
  host.replaceChildren();
  const listOf = (k) => (theme && Array.isArray(theme[k]) ? theme[k].filter((x) => typeof x === 'string') : []);
  let artTotal = 0;
  for (const [kind, dir, cap] of [['art', 'art', CAPS.art], ['fonts', 'fonts', CAPS.font]]) {
    const names = new Set(listOf(kind));
    for (const p of files.keys()) if (p.startsWith(dir + '/')) names.add(p.slice(dir.length + 1));
    const ul = mk('ul', 'assetlist');
    for (const n of [...names].sort()) {
      const path = `${dir}/${n}`, f = files.get(path), listed = listOf(kind).includes(n);
      if (f && kind === 'art') artTotal += f.size;
      const li = mk('li');
      li.append(mk('span', 'id', n), mk('span', 'eng', f ? `${f.size} of ${cap} bytes` : 'listed but missing'));
      if (f && !listed) li.append(mk('span', 'eng', 'not listed'));
      const b = mk('button', 'btn small', 'Remove'); b.type = 'button'; b.disabled = !f;
      b.setAttribute('aria-label', `Remove ${n}`);
      b.addEventListener('click', () => onRemove(path));
      li.append(b); ul.append(li);
    }
    host.append(mk('h4', 'assethead', kind === 'art' ? 'Pictures' : 'Fonts'));
    host.append(ul.children.length ? ul : mk('p', 'msg tiny', kind === 'art' ? 'No pictures.' : 'No fonts.'));
  }
  host.append(mk('p', 'msg tiny', `Pictures: ${artTotal} of ${CAPS.artAll} bytes in all, ${CAPS.art} each. Fonts: ${CAPS.font} bytes each.`));
}
