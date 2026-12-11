# Theme builder entry Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Before anyone designs a theme they choose a builder (2.0 editor for the Waveshare 3.5", classic v1 for CYD / Waveshare 2.8" / Waveshare 3.5"), a 2.0 how-to page exists, and the installer page points at both; then ship it as v2.0.1.

**Architecture:** The chooser is a new first view (`data-view="choose"`) inside `web/designer/index.html`, driven by the existing `show(view)` switcher in `web/designer/js/app.js`; a tiny pure module decides whether to show it (not when `?theme=` is present). The help page is a static file in `web/designer/v2/`, which `tools/assemble-designer.sh` already copies. The installer gets a static section in `web/native/index.html`. Going live needs a release (only the Release workflow deploys Pages).

**Tech Stack:** static HTML/CSS, ES modules, `node --test` (text checks on HTML, unit tests on pure modules).

**Spec:** `docs/superpowers/specs/2026-12-11-theme-builder-entry-design.md`

## Global Constraints

- Work in `.worktrees/builder-entry` (branch `builder-entry`). Commit trailer: only `Co-Authored-By: Claude <noreply@anthropic.com>`.
- `designer/` stays the v1 wizard's URL; the v1 wizard and the 2.0 editor change only in their header links.
- A link `designer/?theme=<folder>` must open the v1 wizard exactly as today, never the chooser.
- No new colours: reuse classes and tokens in `web/designer/designer.css` and `web/designer/v2/v2.css`.
- Copy: 2.0 editor = "Waveshare 3.5" only"; classic designer = "CYD, Waveshare 2.8" and Waveshare 3.5" (v1 packs still load on 2.0)".
- Gallery URL: `https://em3ritus.github.io/umbravox-community-themes/`. Format docs: `https://github.com/Em3ritus/umbravox/blob/main/docs/v2/format.md`.
- Designer tests: `npm test` (needs `~/emsdk`); installer tests: `node --test web/native/test/*.test.mjs`.

## Review Focus

- `?theme=` present but empty (`designer/?theme=`): `themeParam` returns null, so the chooser shows; nothing breaks (Task 1 test).
- Pressing the Start step button while the chooser is up goes to Start (the step bar stays usable) (Task 1 text test that `show('start')` is wired from the classic button and the Start step keeps `data-view="start"`).
- Boot failure: `#boot-fail` must still be visible above the chooser on an old browser (Task 1: chooser markup sits after `#boot-fail`).
- A relative link on the help page resolving wrongly once assembled under `designer/v2/` (Task 2 test pins `../` and `./` hrefs).
- The installer's new links resolve from the site root (`designer/v2/`, not `./v2/`) (Task 3 test).

---

### Task 1: Builder chooser on `designer/`

**Files:**
- Create: `web/designer/js/chooser.js`
- Modify: `web/designer/index.html` (header link at line 18; new `<section id="view-choose" class="view" data-view="choose">` as the first child of `<main>`; `view-start` gets `hidden`)
- Modify: `web/designer/js/app.js` (boot, near `await openFromGallery()` at ~line 1180; a click handler for the classic button)
- Modify: `web/designer/designer.css` (only if a card layout needs it; reuse existing `.card`, `.two`, `.btn` styles)
- Test: `web/designer/test/chooser.test.mjs`

**Interfaces:**
- Produces: `export function wantsChooser(search: string): boolean` in `web/designer/js/chooser.js` = `themeParam(search) === null` (import `themeParam` from `./gallery.js`).

- [ ] **Step 1: Write the failing tests** in `web/designer/test/chooser.test.mjs` (style of `layout-wiring.test.mjs`, `read` from `./_util.mjs`):
  - `wantsChooser('')` is true; `wantsChooser('?theme=slick')` is false; `wantsChooser('?theme=')` is true; `wantsChooser('?other=1')` is true.
  - html has `<section id="view-choose" class="view" data-view="choose">` (not hidden) and `<section id="view-start" class="view" data-view="start" hidden>`.
  - the chooser contains `href="./v2/"` with text matching `/2\.0 editor/` and `/Waveshare 3\.5" only/`; a button `id="choose-classic"` with nearby text matching `/CYD/` and `/2\.8"/`; `href="./v2/help.html"`; the gallery URL.
  - `#boot-fail` appears in html before `id="view-choose"`.
  - the header 2.0 link is no longer `class="step"`: `assert.match(html, /<a class="btn go[^"]*" href="\.\/v2\/">/)`.
  - app.js imports `wantsChooser` from `'./chooser.js'`, calls `wantsChooser(location.search)`, and wires `choose-classic` to `show('start')`.
- [ ] **Step 2: Run** `node --test web/designer/test/chooser.test.mjs` → FAIL (module missing).
- [ ] **Step 3: Implement** `chooser.js`, the section, the header link (`class="btn go"`, keep text "Waveshare 2.0 themes"), and in app.js boot: `show(wantsChooser(location.search) ? 'choose' : 'start')` before `openFromGallery()`; `choose-classic` click → `show('start')`. Check `show()`'s step loop treats an unknown view `choose` safely (no step has `data-view="choose"`, so none gets `aria-current`; that is fine).
- [ ] **Step 4: Run** `npm test` → all pass (existing tests that assert Start is visible by default must be updated only if they pin the `view-start` tag; list any changed).
- [ ] **Step 5: Commit** `feat(designer): choose a builder before designing (2.0 editor or classic)`.

### Task 2: 2.0 help page and the editor's Help link

**Files:**
- Create: `web/designer/v2/help.html` (links `./v2.css`; header like `v2/index.html` lines 11-14 with "Open the editor" `href="./"` and "Back to the designer" `href="../"`)
- Modify: `web/designer/v2/index.html:13` (add `<a class="step" href="./help.html">Help</a>` to the header nav)
- Test: `web/designer/test/v2-help.test.mjs`

- [ ] **Step 1: Write the failing tests**: help.html exists; has `<title>` containing "2.0"; sections (h2) for the five steps in order: open the editor, pick a starting point, design it, put it on your device, share it; text contains `MENU > THEMES`, `/themes/`, `Install over USB`, `Download zip`, `Share`, `3 seconds`, `Chrome or Edge`; links `href="./"`, `href="../"`, the format docs URL, the gallery URL; a v1 vs 2.0 note mentions `CYD`. `v2/index.html` contains `href="./help.html"`. `tools/assemble-designer.sh` still contains `cp -r "$SRC/v2/." "$OUT/v2/"`.
- [ ] **Step 2: Run** `node --test web/designer/test/v2-help.test.mjs` → FAIL.
- [ ] **Step 3: Write the page.** Start from the Discord how-to in `private/agent/notes/v2-howto-discord.md` (main checkout, not tracked); plain words, the editor's own button names. Check each button name against `web/designer/v2/index.html` (e.g. Built-in, New blank theme, Example, Gallery, Open folder, Open zip, Download zip, Share, Install over USB).
- [ ] **Step 4: Run** `npm test` → all pass; then `tools/build-designer-wasm.sh && tools/assemble-designer.sh <scratch>/site` and check `<scratch>/site/v2/help.html` exists.
- [ ] **Step 5: Commit** `docs(designer): a how-to page for 2.0 themes, linked from the editor`.

### Task 3: "Make it yours" on the installer page

**Files:**
- Modify: `web/native/index.html` (new `<section>` after the install `<section>`, before "Add a XIAO scanning node")
- Test: `web/native/test/page.test.mjs`

- [ ] **Step 1: Write the failing test** in `page.test.mjs`: html has an `<h2>` matching `/Make it yours/`; that section links `href="designer/v2/"` (text matching `/2\.0 editor/` and `/Waveshare 3\.5"/`), `href="designer/v2/help.html"`, `href="designer/"` (text matching `/CYD/`), and the gallery URL; the footer still has `<a href="designer/">Theme builder</a>`.
- [ ] **Step 2: Run** `node --test web/native/test/page.test.mjs` → FAIL.
- [ ] **Step 3: Add the section**, styled with the page's existing inline `<style>` rules (add at most one rule for a primary link button if none exists, using colours already in that `<style>`).
- [ ] **Step 4: Run** `node --test web/native/test/*.test.mjs` and `python3 tools/test_assemble_native_installer.py` → pass.
- [ ] **Step 5: Commit** `feat(installer): a Make it yours section pointing at the theme builders`.

### Task 4: v2.0.1 and going live (owner present)

**Files:** `device/fw_version.h` (`UMBRAVOX_VERSION_STR "2.0.1"`), `CHANGELOG.md` (new `## v2.0.1 (<date>)`: chooser, help page, installer section; firmware unchanged except the version).

- [ ] **Step 1:** Bump the version and write the changelog entry; `make -C sim test` (background), `npm test`, installer tests, and the four release envs `pio run -e nm-cyd-c5 -e ws-c5-35-v2 -e ws-c5-28-engine -e xiao-c5-node` → all pass. Commit `release(2.0.1): ...`.
- [ ] **Step 2:** Hardware gate (version string is a firmware change): `/hwcheck` on the CYD → 12/12 clean, no PANIC.
- [ ] **Step 3:** superpowers:finishing-a-development-branch: merge `builder-entry` into main locally, tests on the merged tree, remove the worktree.
- [ ] **Step 4 (owner asks in that turn):** push main; CI green; Actions > Release `tag=v2.0.1 prerelease=false dry_run=true` → green; then `dry_run=false`.
- [ ] **Step 5:** Verify live: `https://em3ritus.github.io/umbravox/designer/` shows the chooser, `designer/v2/help.html` returns 200, the installer page has "Make it yours", and `designer/?theme=<a v1 gallery theme>` opens the classic wizard. Update the gallery `FIRMWARE_PIN` to `v2.0.1` only if the owner wants it (not required: v2.0.0 has the same loader).
