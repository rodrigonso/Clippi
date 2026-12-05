#pragma once
#include "agent/ask.h"
#include "agent/tool.h"
#include "app/extensions.h"

struct ShellCaptureIo;
struct AgentPermissionEngine;
struct PersistentShellManager;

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

struct PersistentShellToolContext {
  PersistentShellManager* Manager;
  const ShellToolContext* Shell;
};

PersistentShellManager* PersistentShellManager_Create();
void PersistentShellManager_KillAll(PersistentShellManager* manager);
void PersistentShellManager_Destroy(PersistentShellManager* manager);
AppExtension PersistentShellExtension_Make(PersistentShellManager* manager);

Tool PersistentShellTool(PersistentShellToolContext* context = nullptr);

struct AskUserToolContext {
  AgentAskUser Ask;
  AgentPermissionEngine* Permissions;
};

Tool AskUserTool(AskUserToolContext* context = nullptr);
