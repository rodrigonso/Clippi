#pragma once
#include "agent/primitives.h"
#include "app/hook_config.h"
#include "app/hook_runner.h"
#include "base/arena.h"
#include "base/basics.h"
#include "base/str.h"
#include "tools/exec.h"

struct HookGate;

HookGate* HookGate_Create(Arena* arena, const HookConfig* config,
                          const HookSessionInfo* session, volatile i32* abort);

void HookGate_SetSession(HookGate* gate, const HookSessionInfo* session);

void HookGate_BeforeTool(void* user, Arena* arena, StrView toolName, StrView toolCallId,
                         const ToolArgs* args, AgentToolGateDecision* out);

void HookGate_Decide(Arena* arena, const ExecResult* result, AgentToolGateDecision* out);
