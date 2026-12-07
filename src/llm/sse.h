#pragma once
#include "base/arena.h"
#include "base/str.h"

typedef void (*SseEventFn)(void* user, StrView eventName, StrView data);

struct SseParser {
  StrBuf LineBuffer;
  StrBuf EventName;
  StrBuf EventData;
  bool HasData;
  void* User;
  SseEventFn OnEvent;
};

void SseParser_Init(SseParser* parser, Arena* arena, void* user, SseEventFn onEvent);
void SseParser_Feed(SseParser* parser, StrView chunk);
void SseParser_Finish(SseParser* parser);
