// lists.h -- the list sources a list block draws (stage 4, plan decisions 9, 11): the rows the device already projects
// into the v1 Codex and Echoes scenes, read field by field. Every field is formatted exactly as v1's composeStrip
// formats it (the same snprintf formats), so a row template can rebuild v1's rows pixel for pixel. A null scene (off
// that engine screen) reads no rows and empty words.
#pragma once
#include <stddef.h>
#include "data.h"

namespace v2list {

// Rows to draw now (Codex: none while its list is empty; Echoes: what is projected).
int rows(v2data::Src s, const v2data::Ctx& d);
// Field f (v2data::CodexField / EchoField / OmenField / FileField) of row `row`: text into out (at most cap-1 chars); num: the field as a number
// (rssi in dBm, band 0..2, a flag 0/1; 0 for a text field). Out of range: "" and 0.
void field(v2data::Src s, const v2data::Ctx& d, int row, uint8_t f, char* out, size_t cap, int& num);
// The row's stable key (Codex, Omens: the alert id in decimal), or null (Echoes, Files: see keyText; out of range, no scene).
const char* key(v2data::Src s, const v2data::Ctx& d, int row);
// The window: the first row's 0-based offset in the whole list, rows shown, the list's total.
void page(v2data::Src s, const v2data::Ctx& d, int& offset, int& shown, int& total);
// The words an empty list shows (v1's), or "" when it is not empty.
const char* emptyText(v2data::Src s, const v2data::Ctx& d);
// The second line of those words (Omens), or "" when the source has none (or the list is not empty).
const char* emptyText2(v2data::Src s, const v2data::Ctx& d);
// The tone of the empty words: T_ALERT for Files' NO CARD, else neutral.
v2theme::Tone emptyTone(v2data::Src s, const v2data::Ctx& d);
// The row's key as text into out (Codex and Omens: key(); Files: the absolute index in decimal, plan decision 3). false
// (out is "") when the row is out of range or the source has no keys (Echoes).
bool keyText(v2data::Src s, const v2data::Ctx& d, int row, char* out, size_t cap);

// The longest files.rows title v1's flsr::fileTitle can produce: the longest capturepaths::label ("CLIENT CSV", 10), a space,
// and its identity (id[40]: at most 39). sim/test_v2_lists checks every label against FILE_LABEL_MAX.
constexpr int FILE_LABEL_MAX = 10;
constexpr int FILE_TITLE_MAX = FILE_LABEL_MAX + 1 + 39;

}  // namespace v2list
