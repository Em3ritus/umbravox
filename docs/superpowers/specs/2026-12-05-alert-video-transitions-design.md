# 2.0 alerts, layer 2: video alerts, ten transitions, placed words

Status: draft (2026-12-05), from a brainstorm with the owner. Marks: **(owner)** = the owner decided it;
**(call)** = Claude's call, not objected to, open to correction. Parent: `2026-12-02-v2-alerts-design.md` (layer 1, merged
as acbe224: the `alert` block, the `scan.alert*` modes, `rite` or `clip`, loader rules, tap to dismiss).
Prototypes (throwaway, gitignored): `.superpowers/brainstorm/791856-1796449579/content/` (`transitions.html`,
`bleed-v3.html`, `invocation-v2.html`, `gibson-v2.html`). They are the reference for the look of each transition.

## Intent

A themer should be able to give their alerts a look that is entirely theirs. The owner first asked for a way to design
alert animations in the builder; we worked through "rites as data" (a layer-and-motion workshop) and the owner set it
aside **(owner)**: people make animations in whatever tool they like and bring them in. The builder's job is to take a
GIF or a short video, play it well on the board, and dress its arrival and departure with transitions that feel like
UMBRAVOX: occult, dark, technomantic, a little 90s-hacker.

Layer 1's alert picture (`clip`, an `.art`) cannot do this: an `.art` is drawn 1x and capped at 192 KB and 64 frames, so
a 288x228 card holds about 5 frames and a full-screen HIGH alert 2. The Scan radar's video (`radar.vid`) already solves
the same problem: half-size frames drawn 2x, up to 150 frames, 16 colours, made in the designer from any video.

## Goals

1. **Video alerts (owner).** The alert block plays a GIF or a short video the themer brings, converted by the designer
   the way `radar.vid` is (crop to the block, keep 12 fps, 16 colours, half size, drawn 2x), looping while it shows.
2. **Ten transitions (owner)**, chosen per alert block for the way in and the way out, each with a length. The ten,
   their look fixed by the prototypes and the owner's picks:
   - **Bleed** (owner picked the gorier take): blood pours down; thick, slow, clotted drips of different widths run
     ahead of a wet front, with swollen round tips and a glossy edge; drops break off and fall; splatter lands on the
     picture and dries dark during the hold; blood pools along the bottom. Out: a heavy second pour drowns the picture.
   - **Rune rain**: Matrix-style columns of the board's own 16 runes (`ui/runes.h`) fall; the video is left in their wake.
   - **Hex decode**: the block fills with hex byte pairs that decode cell by cell into the picture; out, it corrupts back.
     (The hex digits are decoration drawn by the firmware, not theme text.)
   - **Cascade**: old DOS-virus style; chunks of the picture drop into place from above; out, it crumbles off the bottom.
   - **Sigil gate**: a burning heptagram opens and the video shows through it; out, it closes.
   - **Tube**: an old CRT switching on (a bright line, then the picture opens); out, it collapses to a line and a dot.
   - **Possession**: static and torn, shifting scanlines settle into the picture, like a hijacked signal.
   - **Burn**: the dark burns away from a glowing edge like paper catching; out, it burns back to ash.
   - **Invocation** (owner: "perfect"): in the dark a summoning circle traces itself (twin rings, a turning ring of the
     board's runes, an inverted pentagram drawn stroke by stroke), candle flames gutter at the pentagram's points,
     smoke is drawn inward and swirls about the circle, lesser sigils (generated seals) burn into the smoke and die,
     embers rise, the circle's glow beats like a slow heart; then the circle swells and the picture tears through on a
     jagged hellfire edge. Out: the smoke swirls back in and drags the picture into a vortex, the sigils return, the
     circle burns back small and seals it to black. **No eyes (owner: out of place).**
   - **Gibson** (a Hackers homage, owner): no text anywhere. A neon grid rushes in, a dense city of glowing towers of
     flickering data cells (cyan, magenta, green, yellow, violet) rises, the camera dives through it, and light floods
     out of the vanishing point onto the video. Out: the camera pulls back; the picture shrinks into the vanishing point
     as the towers stream away. **Easter egg (owner):** a small yellow pager lies on the grid floor partway along the
     dive (its screen blinks green, a red LED flashes), visible for about a third of a second on the way in only.
3. **Placed words and fonts (owner).** The theme places each alert line (the eye rune, the threat name, the reason,
   the device name, the confidence) inside the alert block and picks each line's font from the theme's fonts.
4. The designer previews all of it as the board draws it (wasm, the same C), in the static preview's Fire alert and in
   Try it, with a way to replay the in and out transitions on demand.

## Non-goals

- Drawing tools or user-authored animation data (the rite workshop) **(owner)**. The six built-in rites stay as they
  are, pixel-identical, selectable as today.
- Transitions on the six built-in rites (they have their own strike phase) **(call)**: transitions apply to a picture
  or video only.
- Alerts on screens other than Scan; sound; the CYD; v1 packs (unchanged from layer 1).
- User-made transitions. The ten are firmware code; a theme chooses and times them.

## Anti-goals (what would make this a failure even if it works)

- An alert a user cannot read or cannot dismiss. A video under the words can flash white behind white text; nothing a
  theme does may make the words unreadable or slow a dismiss.
- A transition that drops the Scan screen's frame rate below what the meter promised, or a video that starves the
  board of memory (the C5 has no FPU and scarce internal RAM; see `docs/lessons.md`).
- A transition that looks like a cheap fade. The owner wants each to feel made for this project.

## Constraints

- **Speed.** Median Scan draw is about 12 ms on the C5; a rise past about 14 ms is a regression (CLAUDE.md). A playing
  `radar.vid` already takes Scan from about 25 to about 14 frames a second. Transitions are integer-only, built as a
  per-pixel reveal mask (cheap tests, no blending of 150k pixels) plus a little drawing on top; any blend is done on the
  16-entry palette (a fade dims 16 colours, not the frame). Bleed and Gibson are the heaviest: Bleed must test each
  pixel against only the drips whose columns it is in; Gibson draws a capped number of towers, so it will be sparser on
  the board than the browser prototype **(call)**. The meter charges each transition's real cost.
  **(call)** Transitions compute their reveal mask in 2x2 cells (the video's own grain), a quarter of the per-pixel
  cost. While a transition plays the Scan frame rate may dip, to about 10 fps for its 1-3 s (a playing `radar.vid`
  already holds Scan at about 14); the meter reports it as a warning, not a loader refusal. The steady state (video
  with words) must stay inside the meter's normal budget.
- **Memory (call).** Alert videos are resident: loaded with the theme into PSRAM, as `radar.vid` is, so an alert never
  waits on the SD card. The loader caps their total bytes (with the radar clip's) and refuses a theme over it; the
  number is set from PSRAM measurement. Video files are named in the theme like `art` (not a fixed name as
  `radar.vid` is), so the install transport and size checks list them as theme files.
- **Safety stays firmware (layer 1).** The words' text and colours are the firmware's; a tap dismisses at once.
- **One drawing code.** Everything is C in `ui/`, compiled into the firmware and the designer's wasm, so the preview is
  the board. No JavaScript re-implementation of a transition.

## Approaches considered

1. **Rites as data with a workshop editor** (layers of parts with motion). Owner first picked it, then replaced it: users
   can make animations in any tool and bring them in. Dropped **(owner)**.
2. **Keep `.art` clips, raise the budget.** No converter work, but 1x frames waste memory fourfold and still cap at 64
   frames; a full-screen alert stays a slideshow. Rejected.
3. **Video like `radar.vid`, plus firmware transitions (chosen, owner).** Reuses the radar's converter (designer JS and
   `tools/video2radar.py`), the 4-bit format and the 2x player; transitions are firmware code chosen by name.

## Design

### The alert block's new keys (all optional; layer 1 keys unchanged)

```json
{"type": "alert", "rect": [0, 0, 480, 320], "when": "scan.alert.high",
 "video": "omen.vid", "in": "invocation", "in_ms": 1600, "out": "bleed", "out_ms": 900,
 "words": {"name":  {"rect": [40, 200, 400, 36], "font": "grim.fnt"},
           "why":   {"rect": [40, 240, 400, 16]},
           "conf":  {"rect": [40, 262, 400, 20], "font": "grim.fnt"},
           "eye":   {"rect": [224, 150, 32, 32]},
           "device":{"rect": [40, 286, 400, 14]}}}
```

- `video` (not with `rite` or `clip`): a video file in the theme, listed like `art`. Format: `radar.vid`'s (version 2,
  16 colours with its own palette) with the size rule relaxed from "a square 24..102" to "the block's rect halved",
  any aspect **(call)**. Played 2x, centred, looping at its fps, from the moment the "in" transition starts.
- `in` / `out`: one of `bleed runerain hexdecode cascade sigil tube possession burn invocation gibson cut`; omitted = `cut`.
  `in_ms` / `out_ms`: 100..3000 **(call: the owner liked the slower, gorier Bleed, about 2.6 s in the prototype, so the
  ceiling is above the 1 s first proposed)**. `in`/`out` with no `video` (a rite or clip) is refused.
- `words`: optional; omitted = layer 1's firmware layout inside the rect. Each line: a rect inside the block and an
  optional font from the theme's fonts (as text blocks use `font`). The loader refuses a line rect outside the block, or
  smaller than the line needs at its font (the longest text the line can hold, as `alertWordsMin` derives it today,
  measured with the chosen font's widths, not only the 5x7). Too small is refused, as layer 1 refuses alert words that
  do not fit, never shrunk to fit **(call)**; the designer shows the minimum while a line's rect is dragged.

### Readability (call, not objected to)

Every alert line is drawn with a dark outline the theme cannot turn off (the prototypes show it). A line may add a
backing plate (`"plate": true`): a solid strip behind it in the firmware's dark colour. Text colours stay the
firmware's (layer 1's `safeEdge` keeps 3:1).

### Timing

- In: the transition plays over `in_ms` from the alert's first frame; the video runs underneath it. The words appear
  when the in ends (never half-transitioned), even when that is up to 3 s after the alert **(owner, asked directly: the
  words wait for the whole transition rather than appearing within 1 s; a cleaner reveal over faster news)**.
- Dismissed or ended during the in: the out plays from the in's current progress, not a cut **(call)**.
- Hold: the video loops; the words show.
- Out: on dismiss or when the alert ends. The words go at once; the picture plays `out` over `out_ms`; a second tap
  skips it. A dismiss is immediate for the alert gate (layer 1's rule); only the picture lingers.
- The lingering out **(call)**: the alert is over, so the `scan.alert*` modes are off and the Scan screen lays out as
  without an alert. The out is drawn on top of that screen, inside the finished alert block's rect only, and takes
  only one tap target (its rect: skip the out). Every other block draws and takes taps as normal. This is a new
  runner state ("lingering out") the builder adds next to layer 1's alert state.
- A new alert during an out cuts it and starts the new alert's in.

### What a transition reveals against **(call)**

Each transition plays inside the alert block's rect only, against black: the in reveals the video out of black, the
out ends on black (then, the alert being over, the screen behind it). Nothing is composited with the blocks under it.

### Colours

Each transition takes its colours from the theme palette's roles (Bleed's red from the alert edge or a red role, Rune
rain's from the sweep, Gibson's neon from the palette's brightest hues) so it suits the theme it is in **(call; the
builder maps each prototype colour to a role)**.

### Designer

- Alert block panel: a source choice (built-in rite, picture, **video**), a file picker that converts any GIF or video
  the browser plays (reusing the radar converter: crop to the block's aspect, 12 fps, Keep colours), then In and Out
  (a select of the ten plus Cut, and a length slider), and a Words section to place each line (drag rects on the stage,
  pick fonts).
- Preview: Fire alert (static preview and Try it) plays in, hold, out; a "replay in / out" button.
- Checks/meter: the alert estimate includes the video and the heavier of the two transitions.

## Left to the builder

- Each transition's exact maths, kept to the prototype's look and within the frame budget (measure on the board with
  `tools/bootprobe.py` and the meter; Bleed and Gibson first).
- The video cap (count and bytes) from PSRAM measurement; the `.vid` size rule for non-square rects.
- How the words' rects and fonts are edited on the stage (reuse the text block's handles where possible).
- The palette-role mapping per transition.
- Whether `words` is per alert block (as above) or shared by a screen's alert blocks.

## Builder check (2026-12-05)

A reviewer read this as the builder. Settled as calls above: what a transition reveals against and the lingering out;
the frame-rate dip during a transition (2x2 masks, meter warning); resident videos with a total cap; refusing a font
that does not fit. Asked the owner: whether the words may wait for a long in (yes, they wait).
