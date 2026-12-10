# Sharing 2.0 themes: the community repository takes format 2 (design)

Status: approved by owner 2026-12-10 (the calls below were proposed in chat and approved as a set). Stage 8 (2) of
UMBRAVOX 2.0. Builds on `2026-11-17-theme-sharing-design.md` (the v1 pipeline); everything that design says still holds
unless this one changes it.

## Intent and why
2.0 themes (format 2, Waveshare only) rebuild the whole UI as data. The 2.0 editor (`web/designer/v2/`) can download
and install one, but a person cannot offer it to others: the community repository (`../umbravox-community-themes`) only
understands v1 packs, and the 2.0 editor has no Share button and cannot open a gallery theme. 2.0 is not finished until
a theme made in the editor can travel: Share → checked → owner approves → gallery → "open in editor" → tweak → install.

## Goals
- The submission robot accepts a format-2 zip beside v1 zips. A v1 submission behaves exactly as today.
- A format-2 theme is checked with the same compiled device code the 2.0 editor runs, under the same rule as the
  editor's "Download zip": the strict loader accepts it and the speed meter calls no screen red.
- Preview pictures for every screen of a format-2 theme, drawn under the palette the theme was made for.
- The gallery shows format-2 themes (Scan picture on the card, the other screens one click away) with
  "Open in editor" that opens the 2.0 editor with the theme and its palette, and "Download zip".
- The 2.0 editor gets a Share button and `?theme=<folder>` loading, with the v1 behaviour (rename warning, "based on").

## Non-goals
- No change to format 2 itself (no palette key in `theme.json`; the palette rides beside the theme, see below).
- No change to the device firmware.
- No new submission front door (still a GitHub issue form, GitHub account required).
- No live drawing in the gallery page (pictures only, as v1).
- No going live: nothing is pushed. The pipeline is built and tested locally; it goes live with the 2.0 release.

## Anti-goals (a failure even if it works)
- Anything from the v1 design's anti-goal list (code execution from a submission, folder escape, runner exhaustion, an
  unapproved theme in the gallery, the owner's real identity in a tracked file).
- A gallery format-2 theme that the 2.0 editor would refuse to download, or that the device would refuse to load.
- Breaking v1 submissions or v1 gallery entries.

## Constraints (checked 2026-12-10)
- A format-2 theme is a folder: `theme.json` (has `"format": 2`, `"board": "waveshare35"`, `name`, `author`),
  `screens/<id>.json` (≤ 32), `sets/<id>.json` (≤ 4), `art/<name>.art` (≤ 16, each ≤ 196608 B, together ≤ 393216 B),
  `fonts/<name>.fnt` (≤ 4, each ≤ 12800 B), `video/<name>.vid` (≤ 4, together ≤ 393216 B); `theme.json` ≤ 8192 B, a
  screen or set file ≤ 16384 B (`docs/v2/format.md`, Limits and Pictures and fonts). Worst case ≈ 56 files, ≈ 1.4 MB.
- The community repository's `scripts/zipread.mjs` today allows 5 entries, 2 MB, one folder level and the four v1 file
  names only. `scripts/build-index.mjs` already records `format` per theme (`index.json` version 1).
- The 2.0 editor's gate is `downloadGate(result, statuses)` in `web/designer/v2/js/canvas.js`: loader ok, and no
  screen's meter status is `red`; statuses come from `v2.meter(i, palette)` (`web/designer/v2/js/bridge.js`).
- The wasm already runs under Node in the designer tests (`web/designer/test/v2-*.test.mjs`), and the submission
  workflow already installs emscripten at the pinned version and builds the designer wasm.
- `FIRMWARE_PIN` is `v1.3.0`. 2.0 is not tagged or pushed, so the live workflow cannot fetch it yet. Local tests run
  against a local firmware checkout; the pin moves to the 2.0 tag at release.
- A format-2 theme has no palette key; the gallery themes need a matching palette (SLICK 3, CVLT 1, COSMIC MUFFIN 2).

## Approaches considered (for the checker and renderer)
1. **The editor's wasm under Node (chosen).** One Node script in the community repository imports the pinned firmware's
   `web/designer/v2/js/bridge.js` and wasm, loads the unpacked folder, applies the editor's gate, renders every screen
   to PNG. Same code and same rule as the editor; no new toolchain in the workflow. Cost: the check depends on the
   bridge's JS API staying stable across pin moves (it is versioned with the pin, so it moves together).
2. **A native host checker** (`sim/v2_png` grown a `--check` mode, built with g++ in the workflow). Real device code
   too, but the meter gate and reachability would be re-implemented on the native side and could drift from the editor.
3. **Check only with the loader, no meter.** Simplest, but lets through a theme the editor would refuse to download
   (an anti-goal).

## Design

### Submission form (community repository)
- `.github/ISSUE_TEMPLATE/submit-theme.yml` gains an optional dropdown **Palette** with `UMBRAVOX`, `BAPH0MAU5`,
  `COSMIC MUFFIN`, `SLICK` (id `palette`). v1 submissions leave it empty and it is ignored for them.
- `scripts/intake.mjs` `parseSubmission` reads it (optional field, like "Based on"); unknown text → palette 0 for a
  format-2 theme. A missing "Palette" heading (an issue filed from the old form) is accepted as empty.

### Unpacking (`scripts/zipread.mjs`)
- The zip's top folder holds `theme.json`. If it parses with `"format": 2`, the format-2 limits apply; otherwise the v1
  limits and names, unchanged.
- Format-2 limits (builder's call on exact numbers, derived from the format): at most 64 entries plus directory
  entries, zip ≤ 2 MB, unpacked total ≤ 1.6 MB, each file within its format cap. Allowed paths only:
  `theme.json`, `screens/<id>.json`, `sets/<id>.json`, `art/<n>.art`, `fonts/<n>.fnt`, `video/<n>.vid`, where ids and
  names match the format's name rule. Everything else (other folders, deeper paths, links, `..`, absolute paths,
  duplicates, encrypted or unknown-method entries) is refused with one plain line, as v1.
- `themeName` keeps working for both formats.

### Checking and pictures (new `scripts/check-v2.mjs`)
- `node scripts/check-v2.mjs --fw <firmware checkout> --dir <theme folder> --palette N --out <previews dir>`.
- Loads the wasm and `bridge.js` from `<fw>/web/designer/` (built by the workflow from the pinned checkout), hands over
  the files, runs the strict load, computes `meter(i, N)` and the reachable check for every screen, and applies the same
  rule as `downloadGate`. On refusal prints one plain line (the loader's first problem through `problemLine`, or "the
  screen <id> is too slow for the device"), writes nothing, exit 1.
- On success writes `<out>/<screen id>.png` for every screen (480×320, the Waveshare frame the editor shows) and
  `<out>/check.json` (`{palette, screens: [ids], meters: [...]}`), exit 0.
- The workflow runs it in the existing read-only job for format-2 submissions; the v1 steps (`--check-pack`, v1 render)
  run only for v1. The write job stays as is: it never runs anything from the submission.
- The firmware build step adds the 2.0 wasm build (the pin's `tools/build-designer-wasm.sh`).

### Repository layout and index
- `themes/<folder>/` holds the format-2 folder as submitted (with its subfolders); `meta.json` gains `palette`
  (0..3, format 2 only).
- `previews/<folder>/<screen id>.png` for format 2 (v1 keeps `cyd.png`, `waveshare.png`).
- `index.json` stays version 1 and adds, for a format-2 theme, `palette` and `screens` (ids in manifest order); `files`
  lists the relative paths with subfolders. The staging step re-validates paths with the same rules as `zipread`.
- `findClash` applies to both formats together (one namespace of folders and names).

### Pull request
- The body shows the Scan picture large and the other screens as a grid of small pictures, plus palette and meter
  figures. Same close-earlier / re-run-on-edit behaviour as v1.

### Gallery (`site/`)
- A format-2 card shows the Scan picture, name, author, "based on", a "2.0 · Waveshare" mark, and a "Screens" toggle
  that shows the other pictures (loaded lazily). Actions: **Open in editor** →
  `…/umbravox/designer/v2/?theme=<folder>`, and **Download zip** (built in the page from `files`, as v1 does).
- v1 cards unchanged.

### 2.0 editor (`web/designer/v2/`)
- **Share** button beside Download zip, enabled by the same `downloadGate`. It saves the same zip and opens the form
  with `template`, `title`, `theme-name`, `author`, `based-on` and `palette` filled (reusing `../../js/share.js`;
  `shareUrl` gains an optional palette). Rename warning when the name equals the gallery name it was opened from.
- `?theme=<folder>`: validated against `FOLDER_RE`, must be listed in the community `index.json` with `format: 2`; the
  editor fetches the listed files from `THEMES_SITE/themes/<folder>/`, loads them through the same path as opening a
  zip, sets the palette from the entry, and remembers the folder as "based on". Any failure: a plain message, the
  editor stays usable with the built-in theme. Nothing else from the URL is used.

## Settled after the builder check (assistant's calls, 2026-12-10)
1. **Zip layout.** The 2.0 editor's `toZip` writes the theme's files at the zip root, with no top folder. `zipread`
   accepts both shapes for format 2: files at the root, or under exactly one top folder. The folder name in the
   repository comes from the theme's name by the designer's `folderName` rule (the v1 rule), never from the zip. The
   editor's zip is not changed. The Share zip is the same as its Download zip.
2. **Tests without the firmware.** Zip, form, index, staging and gallery tests use small fixtures built in the test
   (as v1 does) and need no firmware. `check-v2` tests need the built firmware: they read `UMBRAVOX_FW` (a firmware
   checkout with `web/designer/` built) and are skipped with a visible "skipped: set UMBRAVOX_FW" when it is unset.
   They are run locally against this repository. `tests.yml` stays without emscripten until the pin moves.
3. **Old pin.** If the pinned firmware has no 2.0 editor bridge (`web/designer/v2/js/bridge.js` missing), a format-2
   submission is refused politely: "2.0 themes are accepted from the UMBRAVOX 2.0 release on." It is not a workflow
   failure.
4. **Which palette the speed gate uses.** Only the submitter's chosen palette, the same as the editor's gate (the meter
   follows the palette in the editor). The pull request also lists the meter under all four palettes for the owner,
   as information only. If the Palette field is empty or unknown, the gate and pictures use palette 0 (UMBRAVOX).
5. **Runaway runs.** The check step runs under `timeout 300` with `node --max-old-space-size=1024`, and the read-only
   job gets `timeout-minutes: 15`. A timeout is refused as "The check took too long; the theme is too heavy to
   check." The loader's own caps bound the work.
6. **Site.** `assemble-site.mjs` copies format-2 `files` with their subfolders. It checks the format-2 previews
   (`<screen>.png` per listed screen) in place of `cyd.png` and `waveshare.png`. The editor and the themes site share
   the origin `em3ritus.github.io` (v1 design), so `?theme=` needs no CORS change.

## Left room for
- Moving the pin to the 2.0 tag is a one-line change plus a CI run.
- A future format 3 follows the same split by `theme.json` `format`.

## Left to the builder
- Exact zip limit numbers within the constraints above, PNG encoding (reuse the v1 renderer's encoder), picture scale
  in the gallery and the PR, styling.
- Whether `check-v2.mjs` imports `bridge.js` directly or a thin Node wrapper over the same exports.

## How it will be verified
- Community repository (`npm test`): zipread format-2 cases (accepted SLICK zip; refused: deeper path, unknown folder,
  oversize art, too many entries, `..`, link, v1 names mixed in), form parsing with and without Palette, index with a
  format-2 theme, clash across formats, check-v2 on the three gallery themes (accepted, 12 PNGs each) and on a broken
  theme and a too-slow theme (refused with the right line), workflow-shape tests updated, gallery page test for a
  format-2 card.
- Firmware repository (`npm test`): v2 Share URL parameters including palette, rename warning, `?theme=` validation and
  loading from a stubbed fetch, failure path keeps the editor usable.
- Not verifiable before release: the live workflow on GitHub and a real end-to-end submission (needs the 2.0 tag and a
  push, owner's word). A local dry run of the workflow steps against the local firmware checkout stands in.
