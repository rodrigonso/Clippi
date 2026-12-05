#pragma once

#include "base/arena.h"
#include "base/basics.h"
#include "base/str.h"

enum class ProcessFileLockStatus : u8 { Acquired, Busy, IoError };

struct ProcessFileLock {
  alignas(8) byte Storage[16];
  bool Held;
};

ProcessFileLockStatus ProcessFileLock_TryAcquire(Arena* scratch, StrView path,
                                                 ProcessFileLock* out);
void ProcessFileLock_Release(ProcessFileLock* lock, StrView path);

bool ProcessFileLock_IsHeld(Arena* scratch, StrView path);
