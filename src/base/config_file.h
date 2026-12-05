#pragma once
#include "base/arena.h"
#include "base/basics.h"
#include "base/str.h"

enum class ConfigFileReadResult : u8 {
  Success,
  Missing,
  Failure,
};

ConfigFileReadResult ConfigFile_ReadAll(Arena* arena, StrView path, StrView* out);

bool ConfigFile_EnsureParentDir(Arena* arena, StrView path);

bool ConfigFile_WriteAtomic(Arena* arena, StrView path, StrView content);
