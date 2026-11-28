#include "base/file_io.h"
#include "base/win32_utf8.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

bool RegularFileSize(FILE* file, u64* out) {
#if defined(_WIN32)
  struct _stat64 info;
  if (_fstat64(_fileno(file), &info) != 0 || (info.st_mode & _S_IFMT) != _S_IFREG)
    return false;
#else
  struct stat info;
  if (fstat(fileno(file), &info) != 0 || !S_ISREG(info.st_mode)) return false;
#endif
  *out = (u64)info.st_size;
  return true;
}

constexpr u64 FILE_READ_GROWTH_FLOOR = (u64)64 << 10;

}

FileIoResult File_Open(Arena* arena, StrView path, const char* mode, FILE** out) {
  *out = nullptr;
  errno = 0;
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  wchar_t nativeMode[8] = {};
  StrView modeView = SV(mode);
  if (!modeView.Length || modeView.Length >= 8 || !Win32_Path(path, native, 4096)) {
    errno = EINVAL;
    return FileIoResult::OpenFailed;
  }
  for (u32 i = 0; i < modeView.Length; i++) nativeMode[i] = (wchar_t)(u8)mode[i];
  *out = _wfopen(native, nativeMode);
  int error = errno;
#else
  usize mark = arena->Used;
  *out = fopen(StrView_DupCStr(arena, path), mode);
  int error = errno;
  ArenaRestore(arena, mark);
#endif
  if (*out) return FileIoResult::Success;
  return error == ENOENT ? FileIoResult::Missing : FileIoResult::OpenFailed;
}

FileIoResult File_OpenRead(Arena* scratch, StrView path, FileReader* out) {
  FILE* file = nullptr;
  FileIoResult result = File_Open(scratch, path, "rb", &file);
  out->Handle = file;
  return result;
}

FileIoResult File_ReadChunk(FileReader* file, void* buffer, u32 capacity, u32* count) {
  *count = 0;
  if (!file->Handle || !buffer || !capacity) return FileIoResult::IoError;
  FILE* handle = (FILE*)file->Handle;
  size_t read = fread(buffer, 1, capacity, handle);
  if (ferror(handle)) return FileIoResult::IoError;
  *count = (u32)read;
  return FileIoResult::Success;
}

FileIoResult File_Close(FileReader* file) {
  FILE* handle = (FILE*)file->Handle;
  file->Handle = nullptr;
  return !handle || fclose(handle) == 0 ? FileIoResult::Success : FileIoResult::IoError;
}

FileIoResult File_ReadAll(Arena* arena, StrView path, StrView* out, u64 maxBytes) {
  *out = {};
  if (maxBytes > FILE_READ_MAX_BYTES) maxBytes = FILE_READ_MAX_BYTES;
  FILE* file = nullptr;
  FileIoResult opened = File_Open(arena, path, "rb", &file);
  if (opened != FileIoResult::Success) return opened;

  u64 size = 0;
  bool sized = RegularFileSize(file, &size);
  if (sized && size > maxBytes) {
    fclose(file);
    return FileIoResult::TooLarge;
  }

  usize mark = arena->Used;
  u64 capacity = sized ? size : FILE_READ_GROWTH_FLOOR;
  if (capacity > maxBytes) capacity = maxBytes;
  char* data = (char*)ArenaAlloc(arena, (usize)capacity + 1, 1);
  u64 length = 0;
  FileIoResult result = FileIoResult::Success;
  for (;;) {
    if (length == capacity) {
      // A full buffer is the common end of a regular file; probe one byte for growth or unsized sources.
      int next = fgetc(file);
      if (next == EOF) break;
      if (capacity >= maxBytes) {
        result = FileIoResult::TooLarge;
        break;
      }
      u64 grown = capacity + (capacity > FILE_READ_GROWTH_FLOOR
                                  ? capacity
                                  : FILE_READ_GROWTH_FLOOR);
      if (grown > maxBytes) grown = maxBytes;
      // Extends in place: nothing else allocates from `arena` meanwhile, so these bytes follow the buffer.
      char* extension = (char*)ArenaAlloc(arena, (usize)(grown - capacity), 1);
      FFI(extension != data + capacity + 1);
      capacity = grown;
      data[length++] = (char)next;
      continue;
    }
    size_t count = fread(data + length, 1, (size_t)(capacity - length), file);
    if (count == 0) break;
    length += count;
  }
  if (result == FileIoResult::Success && ferror(file)) result = FileIoResult::IoError;
  if (fclose(file) != 0 && result == FileIoResult::Success)
    result = FileIoResult::IoError;
  if (result != FileIoResult::Success) {
    ArenaRestore(arena, mark);
    return result;
  }
  data[length] = 0;
  *out = StrView{data, (u32)length};
  return FileIoResult::Success;
}

FileIoResult File_WriteAll(Arena* arena, StrView path, StrView content) {
  FILE* file = nullptr;
  FileIoResult opened = File_Open(arena, path, "wb", &file);
  if (opened != FileIoResult::Success) return opened;
  bool ok = !content.Length ||
            fwrite(content.Data, 1, content.Length, file) == content.Length;
  if (fclose(file) != 0) ok = false;
  return ok ? FileIoResult::Success : FileIoResult::IoError;
}

static volatile i32 g_fileTempCounter;

FileIoResult File_WriteAtomic(Arena* arena, StrView path, StrView content) {
  // Preserve symlinks / reparse points by writing through them in place.
#if defined(_WIN32)
  wchar_t native[4096];
  if (Win32_Path(path, native, 4096)) {
    DWORD attrs = GetFileAttributesW(native);
    if (attrs != INVALID_FILE_ATTRIBUTES &&
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
      return File_WriteAll(arena, path, content);
  }
  u32 pid = (u32)GetCurrentProcessId();
  u32 seq = (u32)InterlockedIncrement((volatile LONG*)&g_fileTempCounter);
#else
  usize statMark = arena->Used;
  const char* cpath = StrView_DupCStr(arena, path);
  struct stat st = {};
  bool existed = lstat(cpath, &st) == 0;
  ArenaRestore(arena, statMark);
  if (existed && S_ISLNK(st.st_mode)) return File_WriteAll(arena, path, content);
  u32 pid = (u32)getpid();
  u32 seq = (u32)__atomic_add_fetch(&g_fileTempCounter, 1, __ATOMIC_RELAXED);
#endif

  usize mark = arena->Used;
  StrBuf tmp = StrBuf_Make(arena, path.Length + 48);
  StrBuf_Append(&tmp, path);
  StrBuf_AppendCStr(&tmp, ".clippi-tmp-");
  StrBuf_AppendU64(&tmp, pid);
  StrBuf_AppendChar(&tmp, '-');
  StrBuf_AppendU64(&tmp, seq);
  StrView tmpPath = StrBuf_View(&tmp);

  FILE* file = nullptr;
  FileIoResult opened = File_Open(arena, tmpPath, "wb", &file);
  if (opened != FileIoResult::Success) {
    ArenaRestore(arena, mark);
    return File_WriteAll(arena, path, content);
  }
#if !defined(_WIN32)
  if (existed) (void)fchmod(fileno(file), st.st_mode & 0777);
#endif
  bool ok = !content.Length ||
            fwrite(content.Data, 1, content.Length, file) == content.Length;
  if (ok && fflush(file) != 0) ok = false;
  if (fclose(file) != 0) ok = false;
  if (!ok || !File_Replace(arena, tmpPath, path)) {
    File_Remove(arena, tmpPath);
    ArenaRestore(arena, mark);
    return FileIoResult::IoError;
  }
  ArenaRestore(arena, mark);
  return FileIoResult::Success;
}

bool File_Remove(Arena* arena, StrView path) {
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  return Win32_Path(path, native, 4096) && _wremove(native) == 0;
#else
  usize mark = arena->Used;
  bool ok = remove(StrView_DupCStr(arena, path)) == 0;
  ArenaRestore(arena, mark);
  return ok;
#endif
}

bool File_Replace(Arena* arena, StrView from, StrView to) {
#if defined(_WIN32)
  (void)arena;
  wchar_t nativeFrom[4096];
  wchar_t nativeTo[4096];
  return Win32_Path(from, nativeFrom, 4096) && Win32_Path(to, nativeTo, 4096) &&
         MoveFileExW(nativeFrom, nativeTo,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  usize mark = arena->Used;
  bool ok = rename(StrView_DupCStr(arena, from), StrView_DupCStr(arena, to)) == 0;
  ArenaRestore(arena, mark);
  return ok;
#endif
}

bool File_Rename(Arena* arena, StrView from, StrView to) {
#if defined(_WIN32)
  (void)arena;
  wchar_t nativeFrom[4096];
  wchar_t nativeTo[4096];
  return Win32_Path(from, nativeFrom, 4096) && Win32_Path(to, nativeTo, 4096) &&
         MoveFileExW(nativeFrom, nativeTo, 0) != 0;
#else
  usize mark = arena->Used;
  bool ok = rename(StrView_DupCStr(arena, from), StrView_DupCStr(arena, to)) == 0;
  ArenaRestore(arena, mark);
  return ok;
#endif
}

bool File_MakeDir(Arena* arena, StrView path) {
  errno = 0;
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return false;
  int result = _wmkdir(native);
#else
  usize mark = arena->Used;
  int result = mkdir(StrView_DupCStr(arena, path), 0700);
  ArenaRestore(arena, mark);
#endif
  return result == 0 || errno == EEXIST;
}

FileIoResult File_Append(Arena* arena, StrView path, StrView content) {
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return FileIoResult::OpenFailed;
  // FILE_APPEND_DATA appends atomically across processes; CRT append mode seeks then writes and can lose records.
  HANDLE file = CreateFileW(native, FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return GetLastError() == ERROR_PATH_NOT_FOUND ? FileIoResult::Missing
                                                  : FileIoResult::OpenFailed;
  DWORD written = 0;
  bool ok = !content.Length ||
            (WriteFile(file, content.Data, content.Length, &written, nullptr) &&
             written == content.Length);
  if (!CloseHandle(file)) ok = false;
  return ok ? FileIoResult::Success : FileIoResult::IoError;
#else
  FILE* file = nullptr;
  FileIoResult opened = File_Open(arena, path, "ab", &file);
  if (opened != FileIoResult::Success) return opened;
  // Unbuffered, so the record reaches O_APPEND as a single write.
  setvbuf(file, nullptr, _IONBF, 0);
  bool ok = !content.Length ||
            fwrite(content.Data, 1, content.Length, file) == content.Length;
  if (fclose(file) != 0) ok = false;
  return ok ? FileIoResult::Success : FileIoResult::IoError;
#endif
}
