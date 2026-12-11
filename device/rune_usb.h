// Rune over USB: the console port doubles as a Sigil link (handheld engine builds and the screenless core).
// The session stays silent until a known Sigil command (lower case, sigilwire::parseCmd) arrives, so a plain
// console user never sees @SIGIL lines and our upper-case commands are untouched. Loop task only.
#pragma once

namespace usbrune {
// True when the session took the line; false leaves it to the console.
bool command(const char* line);
// Send what the session has queued (budget 2 lines per call); never blocks the loop.
void pump();
}
