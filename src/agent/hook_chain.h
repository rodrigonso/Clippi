#pragma once

#include "agent/hooks.h"

constexpr u32 AGENT_HOOK_CHAIN_CAPACITY = 8;

struct AgentHookChain {
  AgentHarnessHooks Links[AGENT_HOOK_CHAIN_CAPACITY];
  u32 Count;
};

bool AgentHookChain_Add(AgentHookChain* chain, const AgentHarnessHooks* hooks);

AgentHarnessHooks AgentHookChain_Compose(AgentHookChain* chain);
