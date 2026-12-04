#pragma once
#include "base/str.h"

// A raw \r, tab, or escape would move the cursor out from under the renderer's cell grid.
void Sanitize_Display(StrBuf* out, StrView in);
