#pragma once
#include "base/arena.h"
#include "base/str.h"

struct StreamReveal {
  StrBuf Pending;
  u32 Offset;
  u64 LastTickMs;
  u64 DeadlineMs;
  u32 CreditMilliScalars;
};

constexpr u64 kRevealDeadlineMs = 120;

void StreamReveal_Init(StreamReveal* r, Arena* arena);
void StreamReveal_Push(StreamReveal* r, StrView text);
void StreamReveal_Adopt(StreamReveal* r, StrBuf text);
bool StreamReveal_HasPending(const StreamReveal* r);

StrView StreamReveal_NextFrame(StreamReveal* r, u64 nowMs, bool blocked);
