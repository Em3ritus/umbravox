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
// Field f (v2data::CodexField / EchoField) of row `row`: text into out (at most cap-1 chars); num: the field as a number
// (rssi in dBm, band 0..2, a flag 0/1; 0 for a text field). Out of range: "" and 0.
void field(v2data::Src s, const v2data::Ctx& d, int row, uint8_t f, char* out, size_t cap, int& num);
// The row's stable key (Codex), or null (Echoes, out of range, no scene).
const char* key(v2data::Src s, const v2data::Ctx& d, int row);
// The window: the first row's 0-based offset in the whole list, rows shown, the list's total.
void page(v2data::Src s, const v2data::Ctx& d, int& offset, int& shown, int& total);
// The words an empty list shows (v1's), or "" when it is not empty.
const char* emptyText(v2data::Src s, const v2data::Ctx& d);

}  // namespace v2list
