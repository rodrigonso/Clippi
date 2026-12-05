#pragma once
#include "base/str.h"
#include <stdio.h>

enum class FileIoResult : u8 {
  Success,
  Missing,
  OpenFailed,
  IoError,
  TooLarge,
};

constexpr u64 FILE_READ_MAX_BYTES = 0xFFFFFFFEull;

FileIoResult File_Open(Arena* arena, StrView path, const char* mode, FILE** out);

struct FileReader {
  void* Handle;
};

FileIoResult File_OpenRead(Arena* scratch, StrView path, FileReader* out);
FileIoResult File_ReadChunk(FileReader* file, void* buffer, u32 capacity, u32* count);
FileIoResult File_Close(FileReader* file);

FileIoResult File_ReadAll(Arena* arena, StrView path, StrView* out,
                          u64 maxBytes = FILE_READ_MAX_BYTES);

FileIoResult File_WriteAll(Arena* arena, StrView path, StrView content);
FileIoResult File_WriteAtomic(Arena* arena, StrView path, StrView content);

bool File_Remove(Arena* arena, StrView path);
bool File_Replace(Arena* arena, StrView from, StrView to);
bool File_Rename(Arena* arena, StrView from, StrView to);
bool File_MakeDir(Arena* arena, StrView path);
FileIoResult File_Append(Arena* arena, StrView path, StrView content);
