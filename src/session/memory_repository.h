#pragma once

#include "base/thread.h"
#include "session/repository.h"

struct MemorySession;

struct MemoryRepository {
  Arena Mem;
  Mutex Lock;
  Array<MemorySession*> Sessions;
  u64 AppendCalls;
  u64 ReadAllCalls;
  u64 FailOnAppendCall;
  bool Initialized;
};

void MemoryRepository_Init(MemoryRepository* repository);
void MemoryRepository_Destroy(MemoryRepository* repository);
SessionRepository MemoryRepository_AsRepository(MemoryRepository* repository);

void MemoryRepository_FailAfterAppends(MemoryRepository* repository,
                                       u32 successfulCalls);
void MemoryRepository_ClearFailure(MemoryRepository* repository);
