#pragma once

#include "agent/harness.h"
#include "tui/tui.h"

void TuiBridge_HarnessEvent(void* user, const AgentHarnessEvent* ev);

TuiPermissionMode TuiBridge_ToTuiPermissionMode(AgentPermissionMode mode);
AgentPermissionMode TuiBridge_FromTuiPermissionMode(TuiPermissionMode mode);

TuiAgentHooks TuiBridge_AgentHooks(AgentHarness* harness);
