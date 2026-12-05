#include "base/process_file_lock.h"

#include <string.h>

#if defined(_WIN32)
#include <windows.h>

#include "base/win32_utf8.h"

static_assert(sizeof(HANDLE) <= sizeof(((ProcessFileLock*)nullptr)->Storage),
              "ProcessFileLock storage too small");

ProcessFileLockStatus ProcessFileLock_TryAcquire(Arena* scratch, StrView path,
                                                 ProcessFileLock* out) {
  if (!scratch || !out || path.Length == 0) return ProcessFileLockStatus::IoError;
  *out = ProcessFileLock{};
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return ProcessFileLockStatus::IoError;
  HANDLE handle = CreateFileW(native,
                              GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr,
                              OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE,
                              nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    DWORD error = GetLastError();
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION ||
        error == ERROR_ACCESS_DENIED || error == ERROR_DELETE_PENDING)
      return ProcessFileLockStatus::Busy;
    return ProcessFileLockStatus::IoError;
  }
  memcpy(out->Storage, &handle, sizeof(handle));
  out->Held = true;
  return ProcessFileLockStatus::Acquired;
}

void ProcessFileLock_Release(ProcessFileLock* lock, StrView path) {
  (void)path;
  if (!lock || !lock->Held) return;
  HANDLE handle = nullptr;
  memcpy(&handle, lock->Storage, sizeof(handle));
  CloseHandle(handle);
  *lock = ProcessFileLock{};
}

bool ProcessFileLock_IsHeld(Arena* scratch, StrView path) {
  if (!scratch || path.Length == 0) return false;
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return false;
  HANDLE handle =
      CreateFileW(native, GENERIC_READ,
                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    DWORD error = GetLastError();
    return error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION ||
           error == ERROR_ACCESS_DENIED || error == ERROR_DELETE_PENDING;
  }
  CloseHandle(handle);
  return false;
}

#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static_assert(sizeof(int) <= sizeof(((ProcessFileLock*)nullptr)->Storage),
              "ProcessFileLock storage too small");

namespace {

bool NativePath(StrView path, char* buffer, u32 capacity) {
  if (path.Length == 0 || path.Length + 1 > capacity) return false;
  memcpy(buffer, path.Data, path.Length);
  buffer[path.Length] = '\0';
  return true;
}

}

ProcessFileLockStatus ProcessFileLock_TryAcquire(Arena* scratch, StrView path,
                                                 ProcessFileLock* out) {
  if (!scratch || !out || path.Length == 0) return ProcessFileLockStatus::IoError;
  *out = ProcessFileLock{};
  const char* target = StrView_DupCStr(scratch, path);

  for (u32 attempt = 0; attempt < 8; attempt++) {
    int fd = open(target, O_CREAT | O_RDWR, 0600);
    if (fd < 0) return ProcessFileLockStatus::IoError;

    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
      int error = errno;
      close(fd);
      if (error == EWOULDBLOCK || error == EAGAIN) return ProcessFileLockStatus::Busy;
      return ProcessFileLockStatus::IoError;
    }

    struct stat locked = {};
    struct stat published = {};
    if (fstat(fd, &locked) != 0) {
      close(fd);
      return ProcessFileLockStatus::IoError;
    }
    if (stat(target, &published) == 0) {
      if (locked.st_dev == published.st_dev && locked.st_ino == published.st_ino) {
        memcpy(out->Storage, &fd, sizeof(fd));
        out->Held = true;
        return ProcessFileLockStatus::Acquired;
      }
    } else if (errno != ENOENT) {
      close(fd);
      return ProcessFileLockStatus::IoError;
    }
    close(fd);
  }
  return ProcessFileLockStatus::Busy;
}

void ProcessFileLock_Release(ProcessFileLock* lock, StrView path) {
  if (!lock || !lock->Held) return;
  int fd = -1;
  memcpy(&fd, lock->Storage, sizeof(fd));
  char native[4096];
  if (NativePath(path, native, (u32)sizeof(native))) unlink(native);
  close(fd);
  *lock = ProcessFileLock{};
}

bool ProcessFileLock_IsHeld(Arena* scratch, StrView path) {
  (void)scratch;
  char native[4096];
  if (!NativePath(path, native, (u32)sizeof(native))) return false;
  int fd = open(native, O_RDONLY);
  if (fd < 0) return false;
  bool held = false;
  if (flock(fd, LOCK_SH | LOCK_NB) != 0) {
    held = errno == EWOULDBLOCK || errno == EAGAIN;
  } else {
    flock(fd, LOCK_UN);
  }
  close(fd);
  return held;
}
#endif
