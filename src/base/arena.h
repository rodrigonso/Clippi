#pragma once
#include "base/basics.h"

struct Arena {
  byte* Base;
  usize Reserved;
  usize Committed;
  usize Used;
};

Arena ArenaCreate(usize reserveBytes = (usize)1 << 30);

void* ArenaAlloc(Arena* a, usize size, usize align);
void ArenaReset(Arena* a);
void ArenaResetSecure(Arena* a);
void ArenaRestore(Arena* a, usize pos);

void ArenaTrim(Arena* a, usize keepBytes);

void ArenaRelease(Arena* a);
void ArenaReleaseSecure(Arena* a);

#define ArenaPushStruct(a, T) (T*)ArenaAlloc((a), sizeof(T), alignof(T))
#define ArenaPushArray(a, T, n) (T*)ArenaAlloc((a), sizeof(T) * (usize)(n), alignof(T))
