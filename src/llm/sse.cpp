#include "llm/sse.h"

#include <string.h>

namespace {

void DispatchEvent(SseParser* parser) {
  if (!parser->HasData) {
    StrBuf_Clear(&parser->EventName);
    return;
  }
  if (parser->OnEvent) {
    parser->OnEvent(parser->User, StrBuf_View(&parser->EventName),
                    StrBuf_View(&parser->EventData));
  }
  StrBuf_Clear(&parser->EventName);
  StrBuf_Clear(&parser->EventData);
  parser->HasData = false;
}

StrView StripSingleLeadingSpace(StrView value) {
  if (value.Length && value.Data[0] == ' ') {
    value.Data++;
    value.Length--;
  }
  return value;
}

bool OnSseLine(void* user, StrView line) {
  SseParser* parser = (SseParser*)user;
  if (line.Length == 0) {
    DispatchEvent(parser);
    return true;
  }
  if (line.Data[0] == ':') return true;

  u32 colon = line.Length;
  for (u32 i = 0; i < line.Length; i++) {
    if (line.Data[i] == ':') {
      colon = i;
      break;
    }
  }
  StrView field = {line.Data, colon};
  StrView value = colon < line.Length
                      ? StripSingleLeadingSpace(
                            StrView{line.Data + colon + 1, line.Length - colon - 1})
                      : StrView{};

  if (StrView_EqCStr(field, "data")) {
    if (parser->HasData) StrBuf_AppendChar(&parser->EventData, '\n');
    StrBuf_Append(&parser->EventData, value);
    parser->HasData = true;
  } else if (StrView_EqCStr(field, "event")) {
    StrBuf_Clear(&parser->EventName);
    StrBuf_Append(&parser->EventName, value);
  }
  return true;
}

}

void SseParser_Init(SseParser* parser, Arena* arena, void* user, SseEventFn onEvent) {
  *parser = {};
  parser->LineBuffer = StrBuf_Make(arena, 4096);
  parser->EventName = StrBuf_Make(arena, 64);
  parser->EventData = StrBuf_Make(arena, 1024);
  parser->User = user;
  parser->OnEvent = onEvent;
}

void SseParser_Feed(SseParser* parser, StrView chunk) {
  if (!parser || !chunk.Length) return;
  StrBuf_Append(&parser->LineBuffer, chunk);
  StrBuf_DrainLines(&parser->LineBuffer, parser, OnSseLine);
}

void SseParser_Finish(SseParser* parser) {
  if (!parser) return;
  if (parser->LineBuffer.Length) {
    StrView tail = StrBuf_View(&parser->LineBuffer);
    if (tail.Length && tail.Data[tail.Length - 1] == '\r') tail.Length--;
    OnSseLine(parser, tail);
    StrBuf_Clear(&parser->LineBuffer);
  }
  DispatchEvent(parser);
}
