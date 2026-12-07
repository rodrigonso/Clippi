#pragma once
#include "base/arena.h"
#include "base/str.h"

void SecretRegistry_RegisterValue(StrView secret);
void SecretRegistry_RegisterEnvName(StrView envName);
bool SecretRegistry_IsScrubbedEnvName(StrView envName);
u32 SecretRegistry_CopyScrubbedEnvNames(Arena* arena, const char** out, u32 capacity);
StrView SecretRegistry_Redact(Arena* arena, StrView text);
void SecretRegistry_ClearForTest();
