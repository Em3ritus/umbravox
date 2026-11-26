# Shared loader case corpus

Run by `sim/test_v2_cases.cpp` (native) and by the designer's node test against the wasm build (same folders, same verdicts).

## Format

A case is the folder `base/` (the minimum theme, as `sim/v2_min_fixture.h` builds it) with the files of `<case>/` laid over it:

- every file in the case folder, at the same relative path, replaces or adds that file (`theme.json`, `screens/x.json`, `art/a.art`);
- `remove` (optional): paths, one per line, deleted from the result (applied after the overrides);
- `io` (optional): one directive per line, what the file source reports, since the device's reads can fail in ways a file cannot show:
  - `size <path> <n>`: the source's size callback returns n for that path (the file's bytes are unchanged). Lets a case be over a
    cap of hundreds of KB without a file of that size;
  - `fail <path>`: reading that path returns an I/O error (the loader's "could not be read");
- `expect`: one line, `ok` or the exact reason; compared after trimming. Not a theme file.

The verdict is `v2theme::load`; when that accepts a theme, `v2assets::load` runs too (art and font caps are
applied there, size before read). Read contract of the source: -1 missing, -2 over the cap given, other negative = I/O error;
size: -1 missing. A 0-byte file counts as missing (read and size both -1), as on the device.

## Cases and the `return say(why, ...)` in `ui/v2/loader.cpp` each covers

Line numbers are of `ui/v2/loader.cpp` at the time of writing. `loader.cpp:37` is `jsonFail`, which every JSON syntax or
shape refusal goes through.

| line | reason | case |
|---|---|---|
| 37 | `<file>: <json error> at byte N` | manifest-bad-json |
| 70 | `<path> missing` | manifest-missing, screen-file-missing, file-zero-bytes |
| 71 | `<path> over N bytes` | manifest-over-cap |
| 72 | `<path> could not be read` | screen-unreadable |
| 846 | open needs a list | open-needs-list |
| 848 | select needs a list | select-needs-list |
| 850 | page needs a list | page-needs-list |
| 855 | list overlaps block N's tap | list-overlaps-tap |
| 858 | a button needs on_tap | button-needs-on-tap |
| 859 | taps need 44x44 | tap-40px |
| 864 | go:detail needs a row | go-detail |
| 868 | a group with on_tap cannot hold taps | group-with-tap |
| 877 | more than one on_hold | two-holds |
| 882 | too many taps | too-many-taps |
| 955 | bad art/font file | art-bad-name, font-bad-name |
| 956 | art/font listed twice | art-listed-twice |
| 957 | too many art files | art-too-many |
| 968 | loader scratch too small | none: the scratch buffer is the caller's, not a file (both callers pass a correct one) |
| 985 | unknown key | manifest-unknown-key |
| 986 | key twice | manifest-key-twice |
| 1010 | bad set id | set-bad-id |
| 1012 | set listed twice | set-listed-twice |
| 1013 | too many sets | sets-too-many |
| 1022 | bad screen id | screen-bad-id |
| 1024 | screen listed twice | screen-listed-twice |
| 1025 | too many screens | screens-too-many |
| 1033 | format must be 2 | format-1 |
| 1034 | board must be waveshare35 | board-wrong |
| 1035 | missing "name" | name-missing |
| 1036 | missing "start" | start-missing |
| 1037 | missing "screens" | screens-missing |
| 1038 | bad name | name-bad |
| 1039 | bad author | author-bad |
| 1045 | start screen not listed | start-not-listed |
| 1046 | menu screen not listed | menu-not-listed |
| 1104 | engine screen missing | engine-missing |
| 1109 | screen cannot be reached | unreachable-screen |

Also: `ok-base` and `ok-plain-screen` (verdict `ok`), `engine-twice` (the once-per-engine rule at `loader.cpp:934`, which says through
the loader context rather than `return say(why, ...)`), and the asset-loader refusals `art-over-cap` (`art/big.art over 196608 bytes`,
`ui/v2/assets.cpp`: the size callback is asked before any read) and `art-missing-file`.

The classic C++ cases in `sim/test_v2_loader.cpp` stay; this corpus is the part both builds run.
