#!/usr/bin/env bash
# Copy the theme designer's runtime files into the published site.
#
#   tools/assemble-designer.sh [OUT]      OUT defaults to web/dist
#
# Copies web/designer/{index.html,designer.css,js/} and the built wasm
# (wasm/uv_preview.js + .wasm) into OUT/designer/. Tests, the wasm sources and
# object files, and node_modules are NOT copied. Run tools/build-designer-wasm.sh
# first; this refuses to publish a designer without its preview.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${1:-web/dist}/designer"
SRC=web/designer

for f in "$SRC/index.html" "$SRC/designer.css" "$SRC/js/limits.json" \
         "$SRC/wasm/uv_preview.js" "$SRC/wasm/uv_preview.wasm"; do
    [ -f "$f" ] || { echo "assemble-designer: missing $f (run tools/build-designer-wasm.sh)" >&2; exit 1; }
done

rm -rf "$OUT"
mkdir -p "$OUT/js" "$OUT/wasm"
cp "$SRC/index.html" "$SRC/designer.css" "$OUT"/
cp "$SRC"/js/* "$OUT/js/"
cp "$SRC/wasm/uv_preview.js" "$SRC/wasm/uv_preview.wasm" "$OUT/wasm/"
# The built-in pixel fonts, converted to the device format, with their licences beside them.
node tools/bdf2fnt.mjs "$SRC/fonts" "$OUT/fonts"
cp "$SRC/fonts/LICENSES.md" "$OUT/fonts/"
cp -r "$SRC/fonts/licenses" "$OUT/fonts/"
# Designer 2.0: the v2 page folder (if present) and the built-in v2 theme's JSON sources (the viewer fetches v2/builtin/).
mkdir -p "$OUT/v2"
[ -d "$SRC/v2" ] && cp -r "$SRC/v2/." "$OUT/v2/"
cp -r ui/v2/builtin "$OUT/v2/builtin"
cp -r docs/v2/examples/blank "$OUT/v2/blank"
cp -r docs/v2/examples/blocks-demo "$OUT/v2/example"
mkdir -p "$OUT/v2/gallery"
for g in slick cvlt cosmic-muffin grimoire em3ritus; do cp -r "docs/v2/examples/$g" "$OUT/v2/gallery/$g"; done
echo ">> designer assembled in $OUT/"
