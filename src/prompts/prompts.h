#pragma once

#include "base/arena.h"
#include "base/str.h"
#include "prompts/prompt_text.h"

struct PromptVar {
  StrView Key;
  StrView Value;
};

StrView Prompt_Expand(Arena* arena, StrView text, const PromptVar* vars, u32 count);

bool Prompt_Split(StrView text, StrView key, StrView* before, StrView* after);

u32 Prompt_Lines(StrView text, StrView* out, u32 capacity);
