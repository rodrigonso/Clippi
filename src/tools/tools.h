#pragma once
#include "agent/ask.h"
#include "agent/tool.h"

struct ShellCaptureIo;
struct AgentPermissionEngine;

// Re-read every call; mutate only while no tool runs (workers read it).
struct ShellToolContext {
  StrView Directory;
  const ShellCaptureIo* OutputIo;
  bool SandboxEnabled;
  bool SandboxAllowNetwork;
  const StrView* WritableRoots;
  u32 WritableRootCount;
  const StrView* DeniedReadPaths;
  u32 DeniedReadPathCount;
  const AgentPermissionEngine* Permissions;
};

Tool ShellTool(ShellToolContext* context = nullptr);

struct AskUserToolContext {
  AgentAskUser Ask;
  AgentPermissionEngine* Permissions;
};

Tool AskUserTool(AskUserToolContext* context = nullptr);
