#pragma once

#include "json/json.h"

struct JsonSchema {
  const JsonValue* Root;
};

bool JsonSchema_Compile(Arena* arena, StrView schemaJson, JsonSchema* out,
                        StrBuf* err);

bool JsonSchema_Validate(Arena* arena, const JsonSchema* schema,
                         JsonValue* value, StrBuf* err);

