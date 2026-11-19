// builtin.h -- the built-in UMBRAVOX interface as a format-2 theme in flash.
//
// The source files are ui/v2/builtin/theme.json and ui/v2/builtin/screens/*.json;
// tools/embed_v2_builtin.py turns them into ui/v2/builtin_theme.inc (generated,
// checked by `make -C sim v2-builtin-check`). It loads through the same loader as
// an SD theme, so it works with no card and proves the format.
#pragma once
#include <stddef.h>
#include "theme.h"

namespace v2builtin {

struct File { const char* path; const char* text; unsigned len; };

v2theme::Source source();                                         // same -1/-2 contract as an SD source
bool load(v2theme::Theme& out, char* scratch, size_t scratchCap);  // false only on a firmware bug
size_t totalBytes();                                               // embedded JSON bytes (flash cost)

}  // namespace v2builtin
