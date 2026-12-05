#pragma once

#include "agent/harness_event.h"
#include "base/str.h"

SessionResult AgentEventJson_Write(StrBuf* out, const AgentHarnessEvent* event);
void AgentEventJson_WriteResult(StrBuf* out, SessionResult result);
