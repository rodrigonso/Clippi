#pragma once
#include "base/arena.h"
#include "base/array.h"
#include "base/str.h"

struct FsStat {
  bool Exists;
  bool IsDir;
  u64 Size;
  bool IsRegular;
  u64 ModifiedMs;
};

FsStat Fs_Stat(StrView path);
bool Fs_Exists(StrView path);
bool Fs_IsDir(StrView path);
bool Fs_MkdirP(Arena* arena, StrView path);
StrView Fs_RealPath(Arena* arena, StrView path);
bool Fs_Remove(Arena* arena, StrView path);
bool Fs_RemoveTree(Arena* arena, StrView path);

StrView Fs_PermissionPath(Arena* arena, StrView workingDirectory, StrView path);

bool Fs_PathContained(StrView root, StrView path);

bool Fs_IsSep(char c);
char Fs_PathFold(char c);
bool Fs_PathEquals(StrView a, StrView b);
StrView Fs_Parent(StrView path);
StrView Fs_Base(StrView path);
StrView Fs_Ext(StrView path);
StrView Fs_Join(Arena* arena, StrView a, StrView b);
StrView Fs_ToPosix(Arena* arena, StrView path);

struct FsEntry {
  StrView Name;
  bool IsDir;
  u64 Size;
  bool IsSymlink;
  bool IsRegular;
};

Array<FsEntry> Fs_ListDir(Arena* arena, StrView dir, bool* ok);

struct FsIgnorePattern {
  StrView BaseRel;
  StrView Pattern;
  bool DirOnly;
  bool Anchored;
  bool Negated;
};

void Fs_LoadIgnoreFile(Arena* arena, Array<FsIgnorePattern>* patterns,
                       StrView dirAbs, StrView dirRel, StrView fileName);
bool Fs_IsIgnored(const Array<FsIgnorePattern>* patterns, StrView relPath, bool isDir);
