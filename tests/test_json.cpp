#include <string.h>

#include "base/arena.h"
#include "check.h"
#include "json/json.h"
#include "json/schema.h"

void TestJson() {
  Arena a = ArenaCreate();

  const char* doc =
      "{\"name\":\"pi\",\"n\":42,\"f\":3.5,\"ok\":true,\"nope\":false,\"nil\":null,"
      "\"esc\":\"line1\\nline2\\t\\\"q\\\"\",\"arr\":[1,2,3],\"obj\":{\"k\":\"v\"}}";
  JsonValue* root = Json_Parse(&a, SV(doc));
  CHECK(Json_IsObject(root));
  CHECK_ALL(StrView_EqCStr(Json_GetStr(root, "name"), "pi"),
            Json_GetInt(root, "n", 0) == 42, Json_GetNum(root, "f", 0) == 3.5,
            Json_GetBool(root, "ok", false) == true,
            Json_GetBool(root, "nope", true) == false);
  JsonValue* nil = Json_Get(root, "nil");
  CHECK_ALL(nil && nil->Kind == JsonKind::Null,
            StrView_EqCStr(Json_GetStr(root, "esc"), "line1\nline2\t\"q\""));

  JsonValue* arr = Json_Get(root, "arr");
  CHECK_ALL(Json_IsArray(arr), arr->Count == 3,
            arr->Items[1]->Kind == JsonKind::Number &&
                (i64)arr->Items[1]->Number == 2);

  JsonValue* obj = Json_Get(root, "obj");
  CHECK(StrView_EqCStr(Json_GetStr(obj, "k"), "v"));

  JsonValue* uni = Json_Parse(&a, SV("{\"s\":\"\\u00e9\\u4e2d\"}"));
  StrView s = Json_GetStr(uni, "s");
  CHECK_ALL(s.Length == 5,
            (u8)s.Data[0] == 0xC3 && (u8)s.Data[1] == 0xA9,
            (u8)s.Data[2] == 0xE4 && (u8)s.Data[3] == 0xB8 &&
                (u8)s.Data[4] == 0xAD);

  JsonValue* emo = Json_Parse(&a, SV("{\"e\":\"\\ud83d\\ude00\"}"));
  StrView es = Json_GetStr(emo, "e");
  CHECK(es.Length == 4 && (u8)es.Data[0] == 0xF0);

  StrBuf w = StrBuf_Make(&a, 16);
  Json_WriteString(&w, SV("a\"b\\c\nd"));
  StrBuf wrapped = StrBuf_Make(&a, 16);
  StrBuf_AppendCStr(&wrapped, "{\"x\":");
  StrBuf_Append(&wrapped, StrBuf_View(&w));
  StrBuf_AppendCStr(&wrapped, "}");
  JsonValue* rt = Json_Parse(&a, StrBuf_View(&wrapped));
  CHECK(StrView_EqCStr(Json_GetStr(rt, "x"), "a\"b\\c\nd"));

  CHECK(Json_Parse(&a, SV("{bad")) == nullptr);
  CHECK(Json_Parse(&a, SV("{} trailing")) == nullptr);

  const char* truncated[] = {"{", "[", "{\"a\":1,", "{\"a\":1", "[1,", "[1",
                             "{\"a\":[1,2", "[1,]", "{\"a\":1,}"};
  for (const char* text : truncated) CHECK(Json_Parse(&a, SV(text)) == nullptr);
  const char* nonJsonNumbers[] = {"+1",     "inf",   "nan",  "[ +1]", "{\"n\":.5}",
                                  "-Infinity", "-inf", "-nan", "0x10",  "-0x1p4",
                                  "01",     "-01",   "1.",   "1.e5",  "1e",
                                  "1e+",    "-",     "1e400", "-1e400", "[1e999]"};
  for (const char* text : nonJsonNumbers)
    CHECK(Json_Parse(&a, SV(text)) == nullptr);
  CHECK(Json_Parse(&a, SV("-0.5e3")) != nullptr);
  {
    JsonValue* zero = Json_Parse(&a, SV("-0"));
    JsonValue* tiny = Json_Parse(&a, SV("1e-400"));
    JsonValue* exponent = Json_Parse(&a, SV("[0E+2,10e-1]"));
    JsonValue* prefix = Json_Parse(&a, StrView{"12345", 2});
    CHECK_ALL(zero && zero->Number == 0.0, tiny && tiny->Number == 0.0,
              exponent && exponent->Count == 2 && exponent->Items[1]->Number == 1.0,
              prefix && prefix->Number == 12.0);
    StrBuf longNumber = StrBuf_Make(&a, 128);
    StrBuf_AppendCStr(&longNumber, "0.");
    for (u32 i = 0; i < 99; i++) StrBuf_AppendChar(&longNumber, '0');
    StrBuf_AppendCStr(&longNumber, "25e100");
    JsonValue* scaled = Json_Parse(&a, StrBuf_View(&longNumber));
    CHECK(scaled && scaled->Number == 2.5);
  }

  {
    StrBuf deep = StrBuf_Make(&a, 2 * (JSON_MAX_DEPTH + 1) + 1);
    for (u32 i = 0; i < JSON_MAX_DEPTH; i++) StrBuf_AppendChar(&deep, '[');
    for (u32 i = 0; i < JSON_MAX_DEPTH; i++) StrBuf_AppendChar(&deep, ']');
    CHECK(Json_Parse(&a, StrBuf_View(&deep)) != nullptr);
    StrBuf deeper = StrBuf_Make(&a, 2 * (JSON_MAX_DEPTH + 1) + 1);
    for (u32 i = 0; i <= JSON_MAX_DEPTH; i++) StrBuf_AppendCStr(&deeper, "{\"k\":");
    StrBuf_AppendChar(&deeper, '1');
    for (u32 i = 0; i <= JSON_MAX_DEPTH; i++) StrBuf_AppendChar(&deeper, '}');
    CHECK(Json_Parse(&a, StrBuf_View(&deeper)) == nullptr);
    StrBuf hostile = StrBuf_Make(&a, 1 << 20);
    for (u32 i = 0; i < (1u << 20) - 1; i++) StrBuf_AppendChar(&hostile, '[');
    CHECK(Json_Parse(&a, StrBuf_View(&hostile)) == nullptr);
  }

  JsonValue* lone = Json_Parse(&a, SV("{\"s\":\"x\\ud83dy\"}"));
  StrView ls = Json_GetStr(lone, "s");
  CHECK_ALL(ls.Length == 5, ls.Data[0] == 'x', (u8)ls.Data[1] == 0xEF,
            (u8)ls.Data[2] == 0xBF, (u8)ls.Data[3] == 0xBD, ls.Data[4] == 'y');

  struct {
    const char* input;
    const char* expected;
  } cases[] = {
      {"ok \xC3\xA9 \xE4\xB8\xAD \xF0\x9F\x98\x80",
       "ok \xC3\xA9 \xE4\xB8\xAD \xF0\x9F\x98\x80"},
      {"a\xEF\xBF\xBD" "b", "a\xEF\xBF\xBD" "b"},
      {"a\xED" "bBb", "a\xEF\xBF\xBD" "bBb"},
      {"a\xED\xA0\xBD" "b", "a\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD" "b"},
      {"a\xC0\xAF" "b", "a\xEF\xBF\xBD\xEF\xBF\xBD" "b"},
      {"a\xF5\x80\x80\x80" "b",
       "a\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD" "b"},
      {"caf\xE9 ", "caf\xEF\xBF\xBD "},
      {"a\xE4\xB8", "a\xEF\xBF\xBD\xEF\xBF\xBD"},
  };
  for (u32 i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    StrBuf out = StrBuf_Make(&a, 32);
    Json_WriteString(&out, SV(cases[i].input));
    StrView view = StrBuf_View(&out);
    CHECK_ALL(view.Length >= 2, view.Data[0] == '"',
              view.Data[view.Length - 1] == '"',
              StrView_Eq(StrView{view.Data + 1, view.Length - 2},
                         SV(cases[i].expected)));
    StrBuf sanitized = StrBuf_Make(&a, 32);
    StrBuf_AppendCStr(&sanitized, "{\"x\":");
    StrBuf_Append(&sanitized, view);
    StrBuf_AppendCStr(&sanitized, "}");
    CHECK(Json_IsObject(Json_Parse(&a, StrBuf_View(&sanitized))));
  }

  JsonSchema schema = {};
  StrBuf schemaErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Compile(
      &a,
      SV("{\"type\":\"object\",\"properties\":{\"count\":{\"type\":\"integer\","
         "\"minimum\":1},\"enabled\":{\"type\":\"boolean\"},\"items\":{\"type\":"
         "\"array\",\"items\":{\"type\":\"string\"},\"minItems\":1}},\"required\":"
         "[\"count\",\"enabled\",\"items\"],\"additionalProperties\":false}"),
      &schema, &schemaErr));
  JsonValue* coerced =
      Json_Parse(&a, SV("{\"count\":\"2\",\"enabled\":1,\"items\":[3]}"));
  StrBuf validationErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Validate(&a, &schema, coerced, &validationErr));
  StrBuf canonical = StrBuf_Make(&a, 128);
  Json_WriteValue(&canonical, coerced);
  CHECK(StrView_EqCStr(StrBuf_View(&canonical),
                      "{\"count\":2,\"enabled\":true,\"items\":[\"3\"]}"));

  JsonSchema firstValid = {};
  StrBuf firstValidSchemaErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Compile(
      &a,
      SV("{\"oneOf\":[{\"type\":\"string\"},{\"type\":\"number\"}]}"),
      &firstValid, &firstValidSchemaErr));
  JsonValue* ambiguous = Json_Parse(&a, SV("\"1\""));
  StrBuf ambiguousErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Validate(&a, &firstValid, ambiguous, &ambiguousErr));
  CHECK(ambiguous->Kind == JsonKind::String);

  JsonSchema exclusive = {};
  StrBuf exclusiveErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Compile(
      &a,
      SV("{\"oneOf\":[{\"type\":\"number\",\"minimum\":0},"
         "{\"type\":\"number\",\"maximum\":10}]}"),
      &exclusive, &exclusiveErr));
  JsonValue* bothMatch = Json_Parse(&a, SV("5"));
  StrBuf bothMatchErr = StrBuf_Make(&a, 128);
  CHECK(!JsonSchema_Validate(&a, &exclusive, bothMatch, &bothMatchErr));
  JsonValue* singleMatch = Json_Parse(&a, SV("20"));
  StrBuf singleMatchErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Validate(&a, &exclusive, singleMatch, &singleMatchErr));

  JsonSchema hugeMax = {};
  StrBuf hugeMaxErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Compile(
      &a, SV("{\"type\":\"string\",\"maxLength\":5000000000}"),
      &hugeMax, &hugeMaxErr));
  JsonValue* shortStr = Json_Parse(&a, SV("\"hello\""));
  StrBuf shortStrErr = StrBuf_Make(&a, 128);
  CHECK(JsonSchema_Validate(&a, &hugeMax, shortStr, &shortStrErr));

  JsonValue* readableNumber = Json_Parse(&a, SV("{\"n\":0.1}"));
  StrBuf readable = StrBuf_Make(&a, 32);
  Json_WriteValue(&readable, readableNumber);
  CHECK(StrView_EqCStr(StrBuf_View(&readable), "{\"n\":0.1}"));

  JsonValue nonFinite = {};
  nonFinite.Kind = JsonKind::Number;
  nonFinite.Number = 1.0 / (readableNumber->MemberCount - 1.0);
  StrBuf nfOut = StrBuf_Make(&a, 16);
  Json_WriteValue(&nfOut, &nonFinite);
  CHECK(StrView_EqCStr(StrBuf_View(&nfOut), "null"));

  JsonValue* invalid =
      Json_Parse(&a, SV("{\"count\":0,\"enabled\":true,\"items\":[]}"));
  StrBuf invalidErr = StrBuf_Make(&a, 128);
  CHECK(!JsonSchema_Validate(&a, &schema, invalid, &invalidErr));
  CHECK(StrView_Contains(StrBuf_View(&invalidErr), "root.count"));

  JsonSchema unsupported = {};
  StrBuf unsupportedErr = StrBuf_Make(&a, 128);
  CHECK(!JsonSchema_Compile(
      &a, SV("{\"type\":\"string\",\"pattern\":\"^[a-z]+$\"}"),
      &unsupported, &unsupportedErr));
  CHECK(StrView_Contains(StrBuf_View(&unsupportedErr),
                         "unsupported schema keyword"));

  // Pre-sized string parsing avoids doubling waste in the arena.
  {
    Arena parseArena = ArenaCreate();
    StrBuf bigJson = StrBuf_Make(&a, 131200);
    StrBuf_AppendCStr(&bigJson, "{\"s\":\"");
    for (u32 i = 0; i < 65536; i++) StrBuf_AppendChar(&bigJson, i % 100 == 0 ? '\\' : 'x'),
        (i % 100 == 0 ? StrBuf_AppendChar(&bigJson, 'n') : (void)0);
    StrBuf_AppendCStr(&bigJson, "\"}");
    JsonValue* parsed = Json_Parse(&parseArena, StrBuf_View(&bigJson));
    CHECK_ALL(Json_IsObject(parsed), Json_GetStr(parsed, "s").Length == 65536,
              parseArena.Used < 90000);
    ArenaRelease(&parseArena);
  }

  ArenaRelease(&a);
}
