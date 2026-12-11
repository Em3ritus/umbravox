# Sharing 2.0 themes: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The community themes repository accepts, checks, previews, stages and shows format-2 (2.0) themes, and the 2.0
editor can share a theme and open one from the gallery.

**Architecture:** The firmware repository gets `tools/v2-preview.mjs`, which checks a format-2 folder with the editor's
own wasm bridge and gate and draws every screen (the 2.0 twin of `tools/pack-preview.mjs`). The community repository
calls it through a small wrapper, under a timeout, so all coupling to the bridge stays in the pinned firmware.
Everything else in the community repository branches on `format` (1 or 2) and leaves the v1 path as it is.

**Tech Stack:** Node ≥ 20 ESM, `node:test`, emscripten wasm (built by `tools/build-designer-wasm.sh`), GitHub Actions YAML.

**Spec:** `docs/superpowers/specs/2026-12-10-v2-theme-sharing-design.md` (read it, including "Settled after the builder check").

## Global Constraints
- Two repositories. Firmware: worktree `.worktrees/v2-sharing` (branch `v2-sharing`). Community:
  `../umbravox-community-themes`, make a worktree `.worktrees/v2-format -b v2-format` there and add `.worktrees/` to
  its `.gitignore` in the first community commit.
- Commits: author `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`; one trailer,
  `Co-Authored-By: Claude <noreply@anthropic.com>`. Never push. No home paths in tracked files.
- Tests first; show RED before the code. Firmware tests: `npm test` (or `node --test web/designer/test/<file>`);
  community: `npm test` in its worktree.
- v1 behaviour is unchanged: every existing test in both repositories still passes untouched (except where a task says
  it edits one).
- Format-2 file path rule (both repos, one regex each, kept identical):
  `^(theme\.json|(screens|sets)/[a-z0-9_]{1,15}\.json|art/[a-z0-9_-]{1,19}\.art|fonts/[a-z0-9_-]{1,19}\.fnt|video/[a-z0-9_-]{1,19}\.vid)$`
- Format-2 caps: theme.json 8192 B; screen/set file 16384 B; art file 196608 B; font 12800 B; video file 393216 B;
  counts screens 32, sets 4, art 16, fonts 4, videos 4; zip ≤ 2097152 B; unpacked total ≤ 1638400 B; file entries ≤ 64.
- Palettes: 0 UMBRAVOX, 1 BAPH0MAU5, 2 COSMIC MUFFIN, 3 SLICK. Empty or unknown → 0.
- Folder for a format-2 theme: the designer's `folderName(theme.name)` rule (`web/designer/js/pack.js:49`): lower-case,
  runs of non `[a-z0-9]` → `-`, trimmed, ≤ 31, fallback `pack`.
- Copy: refusals are one plain line, no jargon, as the v1 messages are.

## Review Focus
1. A zip from the 2.0 editor (files at the root, no folder) and one zipped by hand around a folder must both be
   accepted, giving the same folder and files. (Task C1 test `accepts both zip shapes`.)
2. An old issue filed before the Palette field existed, or a v1 submission, must parse and behave exactly as before.
   (Task C2 test `form without Palette`.)
3. A format-2 theme whose name folds to an existing gallery folder or name (any format) is refused, not overwritten.
   (Task C4 test `clash across formats`.)
4. A gallery index entry with a path outside the rule (`../x`, `screens/A.json`) must never be fetched by the editor or
   copied by the site. (Task F3 test `refuses a bad listed path`; Task C5 test `assemble refuses a bad path`.)
5. The pinned firmware without `tools/v2-preview.mjs` refuses a 2.0 theme politely instead of failing the run.
   (Task C3 test `old pin`.)

---

### Task F1: `tools/v2-preview.mjs` (firmware)

**Files:**
- Create: `tools/v2-preview.mjs`
- Test: `web/designer/test/v2-preview-tool.test.mjs`

**Interfaces:**
- Consumes: `createV2(M)` (`web/designer/v2/js/bridge.js`: `load(Map<path,{bytes,size}>)`, `meter(i,pal).status`
  ∈ green|amber|red, `render(i,pal)` → `{data: RGBA, width, height}` or null), `downloadGate(result, statuses)`
  (`web/designer/v2/js/canvas.js`), `problemLine(p)` (bridge.js), `encodePng(rgba,w,h)` (`tools/png.mjs`). Load the
  wasm module the way `web/designer/test/_v2wasm.mjs` `loadModule` does (do not import the test helper).
- Produces:
  - `export function checkTheme(v2, files, palette) -> {ok:true, screens:[id], meters:{0:[status],1:[..],2:[..],3:[..]}} | {ok:false, line}`
  - CLI `node tools/v2-preview.mjs <dir> --palette N --out <dir>`: exit 0 writes `<out>/<id>.png` per screen (manifest
    order) and `<out>/check.json` (`{palette, screens, meters}`); exit 1 prints one refusal line on stdout, writes
    nothing; exit 2 usage. Refusal lines: `The device would refuse this theme: <problemLine of the first problem>`;
    `The screen <id> is too slow for the device under the <PALETTE NAME> palette.`

- [ ] **Step 1: Write the failing tests:** `accepts the gallery themes` (CLI on `docs/v2/examples/slick`, `cvlt`,
  `cosmic-muffin` with palettes 3/1/2 into a temp dir: exit 0, 12 PNGs whose names are the manifest's screen ids, each
  starting with the PNG signature, `check.json.screens.length === 12`, `meters` has keys 0-3); `refuses a broken
  theme` (copy slick to temp, write `"format": 3` into theme.json: exit 1, stdout one line starting
  `The device would refuse this theme:`, out dir has no files); `refuses a slow screen` (`checkTheme` with a stub `v2`
  whose `load` returns `{ok:true, screens:[{id:'scan'},{id:'menu'}]}` and `meter(1, p)` returns `{status:'red'}`:
  `{ok:false, line:'The screen menu is too slow for the device under the SLICK palette.'}` for palette 3); `usage`
  (no args: exit 2).
- [ ] **Step 2: Run** `node --test web/designer/test/v2-preview-tool.test.mjs` → FAIL (module missing).
- [ ] **Step 3: Implement** `checkTheme` and the CLI. Read the folder recursively; only paths matching the path rule
  are handed over (others ignored, as the editor ignores them). The gate is `downloadGate` with the statuses under the
  chosen palette.
- [ ] **Step 4: Run** the test → PASS; then `npm test` → all pass.
- [ ] **Step 5: Commit** `feat(tools): v2-preview checks and draws a 2.0 theme for the community gallery`.

### Task F2: Share button in the 2.0 editor (firmware)

**Files:**
- Modify: `web/designer/js/share.js` (shareUrl gains palette), `web/designer/v2/index.html` (button beside
  `#download`, a `#sharemsg` line), `web/designer/v2/js/viewer.js` (handler, gate wiring)
- Test: `web/designer/test/share.test.mjs` (extend), `web/designer/test/v2-share.test.mjs` (new)

**Interfaces:**
- Produces: `shareUrl(theme, basedOn = '', palette = null)`: when `palette` is an integer 0-3 adds
  `palette=<NAME>` with the form's option text (`UMBRAVOX`, `BAPH0MAU5`, `COSMIC MUFFIN`, `SLICK`); otherwise
  unchanged. `export function v2ShareState(gate, name, galleryName) -> {enabled, warn}` in `web/designer/v2/js/canvas.js`:
  enabled iff `gate.ok`, `warn = renameWarning(name, galleryName)`.
- Consumes: `downloadGate`, `renameWarning`, `ed.toZip()`, `palette()`, state `basedOn` from Task F3 (defaults '').

- [ ] **Step 1: Failing tests:** `shareUrl palette` (palette 2 → URL has `palette=COSMIC+MUFFIN`; palette 7 and null →
  no `palette` key; the v1 cases still equal their old strings); `v2ShareState` (gate not ok → disabled; same name as
  gallery → warn text, still enabled).
- [ ] **Step 2: Run** both files → FAIL.
- [ ] **Step 3: Implement.** The button saves the same zip as Download (reuse the download function's code path: one
  helper used by both) and opens `shareUrl({name, author}, basedOn, palette())` in a new tab with `noopener`; the
  message line says what to do next (copy the v1 Share message's wording, adapted: "Saved <name>.zip. ..."). If the
  rename warning is set, show it and do not open the form.
- [ ] **Step 4: Run** → PASS; `npm test` → all pass.
- [ ] **Step 5: Commit** `feat(designer2): Share button for 2.0 themes`.

### Task F3: Open a gallery theme with `?theme=` (firmware)

**Files:**
- Modify: `web/designer/v2/js/files.js` (fetch helpers), `web/designer/v2/js/viewer.js` (startup), `web/designer/js/share.js` (export the path rule)
- Test: `web/designer/test/v2-gallery-link.test.mjs`

**Interfaces:**
- Produces in `share.js`: `export const V2_PATH_RE` (the path rule) and
  `export function galleryEntry(index, folder) -> {ok:true, entry} | {ok:false, why}`: ok only if `folder` matches
  `FOLDER_RE`, `index.themes` has exactly that folder with `format === 2`, every `entry.files` item matches
  `V2_PATH_RE`, `files` has ≤ 64 items and includes `theme.json`; `entry.palette` an integer 0-3 else 0.
- Produces in `files.js`: `export async function fetchListed(base, files, fetchFn = fetch) -> Map<path,{bytes,size}>`
  (throws `Error('<path>: HTTP <status>')` on a failed file; enforces the per-file caps from Global Constraints).
- Viewer: on start, if `location.search` has `theme`, run `galleryEntry` on `THEMES_SITE + 'index.json'`, then
  `fetchListed(THEMES_SITE + 'themes/' + folder + '/', entry.files)`, `show(map, [])`, set `#palette` to
  `entry.palette`, `state.basedOn = folder`, `state.galleryName = entry.name`. Any failure: a plain message in the
  status line ("Could not open the gallery theme <folder>: <why>."), and the editor starts as it does without `?theme`.
  Only `theme` is read from the URL.

- [ ] **Step 1: Failing tests:** `galleryEntry` accepts a good entry; refuses: bad folder (`../x`), folder not
  listed, `format` 1, `refuses a bad listed path` (`screens/A.json`, `../theme.json`, `x/y/z.json`), 65 files, no
  theme.json; palette 9 → 0. `fetchListed` with a stub fetch: returns the map in listed order; a 404 throws
  `screens/scan.json: HTTP 404`; an art file over 196608 bytes throws.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement** the two functions and the startup wiring.
- [ ] **Step 4: Run** → PASS; `npm test` → all pass. (A real-browser check needs the live themes site: list it as
  not verified in the report.)
- [ ] **Step 5: Commit** `feat(designer2): open a gallery theme with ?theme=`.

### Task C1: Unpack format-2 zips (community)

**Files:**
- Modify: `scripts/zipread.mjs`, `scripts/intake.mjs`
- Test: `test/zipread.test.mjs`, `test/intake.test.mjs` (extend; build zips with `test/_zip.mjs`)

**Interfaces:**
- Produces: `readZip(bytes)` → `{ok:true, format:1, folder, files:[{name,data}]}` (v1, unchanged) or
  `{ok:true, format:2, folder, files:[{name: '<relative path>', data}]}` where `folder = folderName(name in theme.json)`;
  `export const V2_PATH_RE`, `export const V2_LIMITS`, `export function folderName(name)` in zipread.mjs.
  `intake.mjs` writes format-2 files with their subfolders and puts `format` in `submission.json`.
- Format detection: find `theme.json` at the root or under one top folder; if it parses with `"format": 2`, apply the
  format-2 rules to every entry (paths relative to that root), else the v1 rules exactly as today.

- [ ] **Step 1: Failing tests:** `accepts both zip shapes` (slick's files at the root, and under `slick/`: same
  `folder:'slick'`, same sorted names, `format:2`); refusals with one line each: a deeper path (`screens/a/b.json`), an
  unknown folder (`music/x.mp3`), an art file of 196609 bytes, 65 file entries, `..`, a link, two top folders, a v1
  file name mixed into a format-2 zip (`emblem.bin`), unpacked total over 1638400; a v1 zip still gives the old result
  (deep-equal to today's for the existing fixtures); intake writes `out/slick/screens/scan.json` and
  `submission.json.format === 2`.
- [ ] **Step 2: Run** `npm test` → the new tests FAIL.
- [ ] **Step 3: Implement.** Keep the v1 branch byte-for-byte where possible; share the entry walk.
- [ ] **Step 4: Run** `npm test` → all pass.
- [ ] **Step 5: Commit** `feat: unpack 2.0 theme zips beside v1 packs` (this commit also adds `.worktrees/` to `.gitignore`).

### Task C2: Palette on the form (community)

**Files:**
- Modify: `.github/ISSUE_TEMPLATE/submit-theme.yml` (dropdown id `palette`, label `Palette`, optional, options in
  palette order, description "For 2.0 themes: the palette the theme was made for. The Share button fills this in."),
  `scripts/intake.mjs` (`parseSubmission` returns `palette` 0-3; heading `Palette` is optional, not in `HEADINGS`)
- Test: `test/intake.test.mjs`, `test/forms.test.mjs`

- [ ] **Step 1: Failing tests:** `form without Palette` (today's fixture body: ok, `palette: 0`); `Palette SLICK` → 3;
  `Palette _No response_` → 0; `Palette nonsense` → 0; forms test: the template has a dropdown with id `palette` whose
  options equal the four names, and the Share URL key matches (`palette`).
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** `submission.json` gains `palette`.
- [ ] **Step 4: Run** `npm test` → all pass. **Step 5: Commit** `feat: the submission form records the palette of a 2.0 theme`.

### Task C3: `scripts/check-v2.mjs` wrapper (community)

**Files:**
- Create: `scripts/check-v2.mjs`
- Test: `test/check-v2.test.mjs`

**Interfaces:**
- Consumes: the CLI contract of Task F1.
- Produces: `export function runCheck({fw, dir, palette, out, timeoutMs = 300000}) -> {ok:true} | {ok:false, line}`
  and a CLI `node scripts/check-v2.mjs --fw <dir> --dir <dir> --palette N --out <dir>` (exit 0, or exit 1 with the
  line on stdout). Runs `process.execPath --max-old-space-size=1024 <fw>/tools/v2-preview.mjs ...` with
  `spawnSync(..., {timeout})`. Lines: missing tool → `2.0 themes are accepted from the UMBRAVOX 2.0 release on.`;
  timeout → `The check took too long; the theme is too heavy to check.`; exit 1 → the tool's first stdout line;
  anything else → `The checks could not finish. A maintainer will look at it.`

- [ ] **Step 1: Failing tests** with fake firmware dirs made in a temp dir (a `tools/v2-preview.mjs` that exits 0 /
  prints a line and exits 1 / loops forever with `timeoutMs: 500` / exits 3), plus `old pin` (no tool file). One more
  test, `real firmware`, runs only when `UMBRAVOX_FW` is set (else `t.skip('skipped: set UMBRAVOX_FW')`): slick with
  palette 3 → ok and 12 PNGs.
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `npm test` → pass; then
  `UMBRAVOX_FW=<firmware worktree> npm test` → `real firmware` passes (needs the wasm built there).
- [ ] **Step 5: Commit** `feat: check 2.0 themes with the pinned firmware's v2-preview, under a time limit`.

### Task C4: Staging, index and pull request text (community)

**Files:**
- Modify: `scripts/propose.mjs` (`stageSubmission`, `prBody`, `commentBody`), `scripts/build-index.mjs`
- Test: `test/propose.test.mjs`, `test/build-index.test.mjs`

**Interfaces:**
- Consumes: artifact layout for format 2: `result.txt`, `submission.json` (`folder,name,author,basedOn,format:2,palette`),
  `pack/<folder>/<paths>`, `previews/<id>.png` + `previews/check.json`.
- Produces: `stageSubmission` re-validates format 2 (every path matches `V2_PATH_RE` and its cap, previews are exactly
  `check.json.screens` + `.png` plus `check.json`, each PNG ≤ 1 MiB with the signature) and writes `themes/<folder>/…`,
  `themes/<folder>/meta.json` (+ `palette`), `previews/<folder>/<id>.png`. `buildIndex` entries for format 2 add
  `palette` (from meta) and `screens` (from theme.json), and `files` lists relative paths with subfolders.
  `prBody` for format 2: Scan picture large, the other screens as a table of small pictures, the palette name and a
  meter table (screen × four palettes) from `check.json`.

- [ ] **Step 1: Failing tests:** stage a format-2 artifact (built in the test from slick + fake 1×1 PNGs + check.json):
  files land under subfolders, meta has `palette`; refused as UNEXPECTED: an extra preview, a missing preview, a
  path outside the rule, an art file over its cap; `clash across formats` (index has v1 `slick`; a format-2 `SLICK`
  is refused with the existing clash line); buildIndex lists a format-2 theme with `palette`, `screens`, nested
  `files`; prBody contains `scan.png` and the palette name; v1 staging tests unchanged.
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `npm test` → all pass.
- [ ] **Step 5: Commit** `feat: stage and index 2.0 themes with a picture of every screen`.

### Task C5: Workflow and site assembly (community)

**Files:**
- Modify: `.github/workflows/submission.yml`, `scripts/assemble-site.mjs`
- Test: `test/workflows.test.mjs`, `test/assemble-site.test.mjs`

**Interfaces:**
- Workflow: after "Unpack", read `FORMAT` and `PALETTE` from `submission.json` into the env (values validated: format
  `1|2`, palette `0-3`). The `make -C fw/sim` / `--check-pack` step and the `pack-preview.mjs` call run only when
  `FORMAT == '1'`. For `FORMAT == '2'`: build the wasm (same step), then
  `timeout 330 node scripts/check-v2.mjs --fw fw --dir "_work/out/$FOLDER" --palette "$PALETTE" --out _work/art/previews`
  with the same refusal handling as the v1 steps. The check job gets `timeout-minutes: 15`. The propose job is not
  changed except to pass the format-2 artifact through `stageSubmission`.
- `assembleSite`: per theme, previews are `cyd.png`,`waveshare.png` for format 1 and `<id>.png` per `screens` for
  format 2; every copied path is checked against the rule for its format first.

- [ ] **Step 1: Failing tests:** workflows: the check job has `timeout-minutes`; the format-1 steps carry
  `if:` with `FORMAT == '1'`; `check-v2.mjs` appears only in the check job; the existing security tests still pass
  unchanged. assemble: a format-2 theme copies nested files and its screen previews; `assemble refuses a bad path`
  (index entry with `../x`) throws.
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `npm test` → all pass.
- [ ] **Step 5: Local dry run:** with `UMBRAVOX_FW` set, run the check job's commands by hand on a zip of slick from
  the editor's `toZip` shape (body fixture from the tests), then `stageSubmission`, `build-index`, `assemble-site` into
  a scratch dir. Record the commands and result in the commit message body.
- [ ] **Step 6: Commit** `feat: the submission workflow checks 2.0 themes; the site carries them`.

### Task C6: Gallery cards for 2.0 themes (community)

**Files:**
- Modify: `site/gallery.js` (`cardHtml`, download), `site/gallery.css`
- Test: `test/gallery-page.test.mjs`

**Interfaces:**
- `cardHtml(t)` for `t.format === 2`: Scan picture (`previews/<f>/scan.png` if `scan` is in `t.screens`, else the
  first screen), a "2.0 · Waveshare" mark, a `<details>` "Screens" with the other pictures (`loading="lazy"`), links
  **Open in editor** → `https://em3ritus.github.io/umbravox/designer/v2/?theme=<f>` and **Download zip**. All text
  escaped as v1 does. Download builds the zip from `t.files` (format-2 rule) under a `<folder>/` top folder.

- [ ] **Step 1: Failing tests:** a format-2 entry renders the mark, the v2 editor link, 11 lazy pictures in the
  details for slick's 12 screens, escaped name; a v1 entry's HTML is unchanged; download skips a listed path outside
  the rule.
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** `npm test` → all pass.
- [ ] **Step 5: Commit** `feat: the gallery shows 2.0 themes and opens them in the 2.0 editor`.

## Order and review
F1 → C1 → C2 → C3 → C4 → C5 → C6 → F2 → F3. One review per task (Sonnet; Opus for C1 and C5: parsers and workflow
security). Whole-branch review of both branches at the end. Do not merge either branch without the owner's word.
