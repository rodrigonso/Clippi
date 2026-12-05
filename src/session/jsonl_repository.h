#pragma once

#include "base/process_file_lock.h"
#include "base/thread.h"
#include "session/repository.h"

struct JsonlLogHandle;

struct JsonlWriterClaim {
  DurableId SessionId;
  StrView ProjectKey;
  JsonlLogHandle* Handle;
  bool Active;
};

struct JsonlRepository {
  Arena Mem;
  Mutex Lock;
  StrView Root;
  Array<JsonlWriterClaim> Claims;
  bool Initialized;
};

void JsonlRepository_Init(JsonlRepository* repository, StrView dataRoot);
void JsonlRepository_Destroy(JsonlRepository* repository);
SessionRepository JsonlRepository_AsRepository(JsonlRepository* repository);

StrView JsonlRepository_SessionPath(Arena* arena, JsonlRepository* repository,
                                    StrView projectKey, DurableId sessionId);

StrView JsonlRepository_SessionDir(Arena* arena, JsonlRepository* repository,
                                   StrView projectKey, DurableId sessionId);
