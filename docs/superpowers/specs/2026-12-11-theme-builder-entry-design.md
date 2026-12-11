# Theme builder entry: a builder chooser, a 2.0 help page, clearer links (short design)

Date: 2026-12-11. Size: small change. Status: approved in conversation, awaiting approval of this write-up.

## Why

After 2.0 shipped, the owner found the 2.0 editor hard to reach: `designer/` opens straight into the v1 wizard, the
2.0 editor is a small "Waveshare 2.0 themes" link at the far right of its header, and the installer page only has a
"Theme builder" link in its footer (pointing to v1). There is also no "how do I make a theme" guide on the site.
Goal: before anyone starts designing, they pick the builder that fits their board, and a 2.0 how-to is one click away.

## Goals

- A splash on `designer/` that asks which builder to use:
  - **Classic designer (v1)**: CYD (NM-CYD-C5), Waveshare 2.8", and the Waveshare 3.5" (v1 packs still load on 2.0).
  - **2.0 editor**: Waveshare 3.5" only. Shown as the first, larger choice.
  - links to the 2.0 help page and the community gallery.
- A 2.0 help page, `designer/v2/help.html`, in the editor's style: what a 2.0 theme is, the five steps (open the
  editor, pick a start, design, put it on the device by USB install or SD card + MENU > THEMES > USE, share), the
  3-second still-finger escape to the built-in menu, a short v1 vs 2.0 note, and links to `docs/v2/format.md` on GitHub.
- A **Help** link in the 2.0 editor header.
- The installer page gets a "Make it yours" section after the install steps: a 2.0 editor button (Waveshare 3.5"),
  the help page, the classic designer (CYD, Waveshare 2.8"), and the gallery. The footer link stays.

## Non-goals and anti-goals

- No change to the v1 wizard or the 2.0 editor beyond the header links.
- Do not move the v1 wizard: `designer/` stays its URL, so old links and bookmarks still reach it (one click more).
- Anti-goal: a gallery link `designer/?theme=<folder>` must NOT stop at the splash; it opens the v1 wizard as today.
- No firmware change.

## Approaches

- **A. Splash as the first view inside `designer/index.html` (chosen).** A new "choose" view shown before Start; the
  classic button reveals the existing Start view, the 2.0 button goes to `v2/`. Skipped when `?theme=` is present.
  Keeps every URL and the v1 code where they are.
- B. Move the v1 wizard to `designer/v1/` and make `designer/` a chooser page. Cleaner URLs, but breaks the gallery's
  `designer/?theme=` links and old bookmarks, and moves files the tests and assembler expect.
- C. Banner on the v1 start page only (first proposal). Owner asked for a choice before designing instead.

## Going live

Only the Release workflow deploys Pages (`docs/RELEASE-MAINTENANCE.md`). After merge: tests, then a **v2.0.1**
release (dry run first) from main; its firmware is unchanged from v2.0.0. CHANGELOG gets a v2.0.1 entry.

## Left to the builder

- Splash wording and card layout (reuse `designer.css` / `v2.css` tokens; no new colours).
- Whether the splash remembers the last choice (default: no; always shown unless `?theme=`).
- Exact help page wording (start from the Discord how-to written in this session).
- Tests: the `?theme=` skip, the splash's two links, and that `help.html` is copied by `tools/assemble-designer.sh`
  (it is, as part of `v2/`) and linked from the editor and the installer.
