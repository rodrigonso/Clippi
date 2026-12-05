#pragma once
#include "app/hook_config.h"
#include "base/arena.h"
#include "base/basics.h"
#include "base/str.h"
#include "base/thread.h"

enum class HookEvent : u8 {
  SessionStart,
  UserPromptSubmit,
  PreToolUse,
  PostToolUse,
  Stop,
  StopFailure,
  SessionEnd,
};

StrView HookEvent_Name(HookEvent event);

struct HookSessionInfo {
  StrView SessionId;
  StrView WorkingDirectory;
  StrView TranscriptPath;
  bool Interactive;
};

struct HookToolInfo {
  StrView Name;
  StrView CallId;
  StrView InputJson;
  bool InputOmitted;
};

struct HookRunner;

constexpr u32 HOOK_SESSION_ID_CAPACITY = 128;
constexpr u32 HOOK_PATH_CAPACITY = 1024;

struct HookSessionStorage {
  char SessionId[HOOK_SESSION_ID_CAPACITY];
  u32 SessionIdLength;
  char WorkingDirectory[HOOK_PATH_CAPACITY];
  u32 WorkingDirectoryLength;
  char TranscriptPath[HOOK_PATH_CAPACITY];
  u32 TranscriptPathLength;
  bool Interactive;
};

void HookSession_Store(HookSessionStorage* out, const HookSessionInfo* source);

HookSessionInfo HookSession_View(const HookSessionStorage* storage);

HookRunner* HookRunner_Create(Arena* arena, const HookConfig* config,
                              const HookSessionInfo* session);

void HookRunner_SetSession(HookRunner* runner, const HookSessionInfo* session);

void HookRunner_Dispatch(HookRunner* runner, HookEvent event, StrView toolName);

void HookRunner_Shutdown(HookRunner* runner, HookEvent finalEvent);

void HookRunner_BuildPayload(StrBuf* out, HookEvent event, const HookSessionInfo* session,
                             const HookToolInfo* tool);
