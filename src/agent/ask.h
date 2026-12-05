#pragma once

#include "base/arena.h"
#include "base/basics.h"
#include "base/str.h"

enum class AgentAskStatus : u8 {
  Unavailable,
  Answered,
  Declined,
};

struct AgentAskRequest {
  StrView Question;
  StrView Category;
  const StrView* Choices;
  u32 ChoiceCount;
  bool AllowFreeText;
};

struct AgentAskResponse {
  AgentAskStatus Status;
  u32 ChoiceIndex;
  StrView Answer;
};

struct AgentAskUser {
  void* User;
  bool (*Ask)(void* user, Arena* arena, const AgentAskRequest* request,
              AgentAskResponse* out);
};

inline AgentAskResponse AgentAskUser_Invoke(const AgentAskUser* ask, Arena* arena,
                                            const AgentAskRequest* request) {
  AgentAskResponse response = {};
  if (!ask || !ask->Ask) return response;
  if (!ask->Ask(ask->User, arena, request, &response)) {
    AgentAskResponse unavailable = {};
    return unavailable;
  }
  return response;
}
