#pragma once
#include "base/str.h"

enum class HttpRetryEventKind : u8 {
  Start,
  End,
};

struct HttpRetryEvent {
  HttpRetryEventKind Kind;
  u32 Attempt;
  u32 MaxRetries;
  u32 DelayMs;
  i32 Status;
  StrView Error;
};

typedef void (*HttpRetryEventFn)(void* user, const HttpRetryEvent* event);

struct HttpRetryPolicy {
  bool Enabled;
  u32 MaxRetries;
  u32 BaseDelayMs;
  u32 MaxDelayMs;
  void* EventUser;
  HttpRetryEventFn OnEvent;
};

HttpRetryPolicy HttpRetryPolicy_Default();

bool IsRetryableError(StrView errorMessage);
