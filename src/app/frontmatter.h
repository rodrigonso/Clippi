#pragma once
#include "base/arena.h"
#include "base/str.h"

struct FrontmatterField {
  StrView Key;
  StrView Value;
};

void Frontmatter_Parse(Arena* arena, StrView content, FrontmatterField* fields,
                       u32 fieldCount, StrView* body);

bool Frontmatter_ParseBool(StrView value);
