#include "tools/fs.h"

#include "base/file_io.h"
#include "base/thread.h"
#include "base/win32_utf8.h"
#include "tools/glob.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

bool Fs_IsSep(char c) { return c == '/' || c == '\\'; }

char Fs_PathFold(char c) {
#if defined(_WIN32)
  c = Ascii_ToLower(c);
#endif
  return Fs_IsSep(c) ? '/' : c;
}

bool Fs_PathEquals(StrView a, StrView b) {
  if (a.Length != b.Length) return false;
  for (u32 i = 0; i < a.Length; i++) {
    if (Fs_PathFold(a.Data[i]) != Fs_PathFold(b.Data[i])) return false;
  }
  return true;
}

#if !defined(_WIN32)
static void Fs_CopyPathToStack(StrView path, char* buf, usize cap) {
  FFI(path.Length >= cap);
  if (path.Length) memcpy(buf, path.Data, path.Length);
  buf[path.Length] = '\0';
}
#endif

static u32 Fs_RootLength(StrView path) {
  if (path.Length == 0) return 0;
#if defined(_WIN32)
  if (path.Length >= 2 && path.Data[1] == ':') {
    if (path.Length >= 3 && Fs_IsSep(path.Data[2])) return 3;
    return 2;
  }
  if (path.Length >= 2 && Fs_IsSep(path.Data[0]) && Fs_IsSep(path.Data[1])) {
    u32 parts = 0;
    for (u32 i = 2; i < path.Length; i++) {
      if (Fs_IsSep(path.Data[i])) {
        parts++;
        while (i + 1 < path.Length && Fs_IsSep(path.Data[i + 1])) i++;
        if (parts == 2) return i + 1;
      }
    }
    return path.Length;
  }
#endif
  return Fs_IsSep(path.Data[0]) ? 1u : 0u;
}

static bool Fs_PathIsAbsolute(StrView path) {
  if (path.Length == 0) return false;
  if (Fs_IsSep(path.Data[0])) return true;
#if defined(_WIN32)
  return path.Length >= 3 && path.Data[1] == ':' && Fs_IsSep(path.Data[2]);
#else
  return false;
#endif
}

static StrView Fs_NormalizedCopy(Arena* arena, StrView path) {
  StrBuf out = StrBuf_Make(arena, path.Length + 1);
  bool lastSep = false;
  for (u32 i = 0; i < path.Length; i++) {
    char c = path.Data[i];
    bool sep = Fs_IsSep(c);
    if (sep) {
      if (!lastSep) StrBuf_AppendChar(&out, c);
      lastSep = true;
    } else {
      StrBuf_AppendChar(&out, c);
      lastSep = false;
    }
  }
  return StrBuf_View(&out);
}

FsStat Fs_Stat(StrView path) {
  FsStat r = {};
  if (path.Length >= 4096) return r;
#if defined(_WIN32)
  wchar_t buf[4096];
  if (!Win32_Path(path, buf, 4096)) return r;
  WIN32_FILE_ATTRIBUTE_DATA data = {};
  if (GetFileAttributesExW(buf, GetFileExInfoStandard, &data)) {
    ULARGE_INTEGER sz;
    sz.LowPart = data.nFileSizeLow;
    sz.HighPart = data.nFileSizeHigh;
    r.Exists = true;
    r.IsDir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    r.Size = sz.QuadPart;
    r.IsRegular = !r.IsDir && !(data.dwFileAttributes & FILE_ATTRIBUTE_DEVICE);
    FILETIME lastWrite = data.ftLastWriteTime;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
      HANDLE h = CreateFileW(buf, FILE_READ_ATTRIBUTES,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
      BY_HANDLE_FILE_INFORMATION info = {};
      if (h == INVALID_HANDLE_VALUE) return FsStat{};
      bool valid = GetFileInformationByHandle(h, &info) != 0;
      if (valid) {
        r.IsDir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        r.IsRegular = !r.IsDir && GetFileType(h) == FILE_TYPE_DISK;
        r.Size = ((u64)info.nFileSizeHigh << 32) | info.nFileSizeLow;
        lastWrite = info.ftLastWriteTime;
      }
      CloseHandle(h);
      if (!valid) return FsStat{};
    }
    ULARGE_INTEGER written;
    written.LowPart = lastWrite.dwLowDateTime;
    written.HighPart = lastWrite.dwHighDateTime;
    const u64 kUnixEpochTicks = 116444736000000000ull;
    if (written.QuadPart > kUnixEpochTicks)
      r.ModifiedMs = (written.QuadPart - kUnixEpochTicks) / 10000ull;
  }
#else
  char buf[4096];
  Fs_CopyPathToStack(path, buf, sizeof(buf));
  struct stat st;
  if (stat(buf, &st) == 0) {
    r.Exists = true;
    r.IsDir = S_ISDIR(st.st_mode) != 0;
    r.Size = st.st_size > 0 ? (u64)st.st_size : 0;
    r.IsRegular = S_ISREG(st.st_mode) != 0;
    r.ModifiedMs = st.st_mtime > 0 ? (u64)st.st_mtime * 1000ull : 0;
  }
#endif
  return r;
}

bool Fs_Exists(StrView path) { return Fs_Stat(path).Exists; }

bool Fs_IsDir(StrView path) {
  FsStat st = Fs_Stat(path);
  return st.Exists && st.IsDir;
}

bool Fs_Remove(Arena* arena, StrView path) {
  if (!path.Length) return false;
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return false;
  DWORD attributes = GetFileAttributesW(native);
  return attributes != INVALID_FILE_ATTRIBUTES &&
         ((attributes & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryW(native)
                                                  : DeleteFileW(native));
#else
  usize mark = arena->Used;
  const char* native = StrView_DupCStr(arena, path);
  struct stat st;
  bool removed = lstat(native, &st) == 0 &&
                 (S_ISDIR(st.st_mode) ? rmdir(native) == 0 : unlink(native) == 0);
  ArenaRestore(arena, mark);
  return removed;
#endif
}

static bool Fs_IsPlainDir(Arena* arena, StrView path) {
#if defined(_WIN32)
  (void)arena;
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return false;
  DWORD attributes = GetFileAttributesW(native);
  return attributes != INVALID_FILE_ATTRIBUTES &&
         (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
         !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
  usize mark = arena->Used;
  struct stat st;
  bool plain = lstat(StrView_DupCStr(arena, path), &st) == 0 && S_ISDIR(st.st_mode);
  ArenaRestore(arena, mark);
  return plain;
#endif
}

bool Fs_RemoveTree(Arena* arena, StrView path) {
  if (!path.Length) return false;
  if (!Fs_Exists(path)) {
#if !defined(_WIN32)
    // A dangling symlink reports missing through stat but still has to go.
    Fs_Remove(arena, path);
#endif
    return !Fs_Exists(path);
  }
  if (!Fs_IsPlainDir(arena, path)) return Fs_Remove(arena, path);
  usize mark = arena->Used;
  bool listed = false;
  Array<FsEntry> entries = Fs_ListDir(arena, path, &listed);
  bool ok = listed;
  for (u32 i = 0; ok && i < entries.Count; i++)
    ok = Fs_RemoveTree(arena, Fs_Join(arena, path, entries.Data[i].Name));
  ArenaRestore(arena, mark);
  return ok && Fs_Remove(arena, path);
}

static bool Fs_MkdirOne(const char* path) {
#if defined(_WIN32)
  wchar_t native[4096];
  if (!Win32_Path(SV(path), native, 4096)) return false;
  if (_wmkdir(native) == 0) return true;
#else
  if (mkdir(path, 0700) == 0) return true;
#endif
  if (errno == EEXIST) return Fs_IsDir(SV(path));
  return false;
}

bool Fs_MkdirP(Arena* arena, StrView path) {
  if (path.Length == 0) return false;
  StrBuf p = StrBuf_Make(arena, path.Length + 1);
  StrBuf_Append(&p, path);
  u32 rootLen = Fs_RootLength(StrBuf_View(&p));
  while (p.Length > rootLen && Fs_IsSep(p.Data[p.Length - 1])) p.Data[--p.Length] = '\0';
  if (p.Length <= rootLen) return true;

  for (u32 i = rootLen; i < p.Length; i++) {
    if (!Fs_IsSep(p.Data[i])) continue;
    char old = p.Data[i];
    p.Data[i] = '\0';
    if (i > rootLen && !Fs_MkdirOne(p.Data)) return false;
    p.Data[i] = old;
  }
  return Fs_MkdirOne(p.Data);
}

#if defined(_WIN32)
static StrView Fs_DosPath(Arena* arena, StrView path) {
  if (StrView_StartsWith(path, SVL("\\\\?\\UNC\\"))) {
    StrBuf normalized = StrBuf_Make(arena, path.Length);
    StrBuf_AppendCStr(&normalized, "\\\\");
    StrBuf_Append(&normalized, StrView{path.Data + 8, path.Length - 8});
    return StrBuf_View(&normalized);
  }
  if (path.Length >= 7 && StrView_StartsWith(path, SVL("\\\\?\\")) &&
      path.Data[5] == ':') return StrView{path.Data + 4, path.Length - 4};
  return path;
}
#endif

StrView Fs_RealPath(Arena* arena, StrView path) {
#if defined(_WIN32)
  wchar_t native[4096], resolved[4096];
  if (Win32_Path(path, native, 4096)) {
    DWORD n = GetFullPathNameW(native, 4096, resolved, nullptr);
    StrView out = {};
    if (n && n < 4096 && Win32_Utf8(arena, resolved, n, &out)) return Fs_DosPath(arena, out);
  }
#else
  const char* in = StrView_DupCStr(arena, path);
  char resolved[4096];
  if (realpath(in, resolved)) return StrView_Dup(arena, SV(resolved));
  // For nonexistent targets, resolve the deepest existing ancestor so relative and absolute
  // spellings produce the same canonical key.
  StrView normalized = Fs_NormalizedCopy(arena, path);
  StrView probe = normalized;
  u32 split = normalized.Length;
  for (;;) {
    StrView parent = Fs_Parent(probe);
    if (parent.Length == 0 || parent.Length == probe.Length) {
      if (realpath(".", resolved)) {
        StrView base = SV(resolved);
        return normalized.Length && normalized.Data[0] == '/'
                   ? normalized
                   : Fs_Join(arena, base, normalized);
      }
      break;
    }
    split = parent.Length;
    const char* parentCStr = StrView_DupCStr(arena, parent);
    if (realpath(parentCStr, resolved)) {
      u32 tailStart = split;
      while (tailStart < normalized.Length && Fs_IsSep(normalized.Data[tailStart])) tailStart++;
      StrView tail = {normalized.Data + tailStart, normalized.Length - tailStart};
      return tail.Length ? Fs_Join(arena, SV(resolved), tail) : StrView_Dup(arena, SV(resolved));
    }
    probe = parent;
  }
  return normalized;
#endif
  return Fs_NormalizedCopy(arena, path);
}

static bool Fs_IsDriveRelative(StrView path) {
#if defined(_WIN32)
  return path.Length >= 2 && path.Data[1] == ':' &&
         !(path.Length >= 3 && Fs_IsSep(path.Data[2]));
#else
  (void)path;
  return false;
#endif
}

static StrView Fs_AbsoluteForPermission(Arena* arena, StrView path,
                                        bool* safe) {
  if (path.Length == 0) {
    *safe = false;
    return StrView{};
  }
  for (u32 i = 0; i < path.Length; i++) {
    if (path.Data[i] == '\0') *safe = false;
  }
#if defined(_WIN32)
  // Drive-relative paths resolve here but stay unsafe; the caller rejects them.
  return Fs_RealPath(arena, path);
#else
  if (Fs_PathIsAbsolute(path)) return StrView_Dup(arena, path);
  char cwd[4096];
  if (!getcwd(cwd, sizeof(cwd))) {
    *safe = false;
    return StrView_Dup(arena, path);
  }
  return Fs_Join(arena, SV(cwd), path);
#endif
}

static StrView Fs_CanonicalExisting(Arena* arena, StrView path, bool* ok) {
  *ok = false;
#if defined(_WIN32)
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096)) return StrView{};
  HANDLE handle = CreateFileW(
      native, FILE_READ_ATTRIBUTES,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (handle == INVALID_HANDLE_VALUE) return StrView{};

  DWORD need = GetFinalPathNameByHandleW(handle, nullptr, 0,
                                         FILE_NAME_NORMALIZED);
  if (!need) {
    CloseHandle(handle);
    return StrView{};
  }
  wchar_t* finalPath = ArenaPushArray(arena, wchar_t, (usize)need + 1);
  DWORD length = GetFinalPathNameByHandleW(handle, finalPath, need + 1,
                                            FILE_NAME_NORMALIZED);
  CloseHandle(handle);
  if (!length || length > need) return StrView{};

  StrView result = {};
  if (!Win32_Utf8(arena, finalPath, length, &result)) return StrView{};
  *ok = true;
  return Fs_DosPath(arena, result);
#else
  char resolved[4096];
  const char* native = StrView_DupCStr(arena, path);
  if (!realpath(native, resolved)) return StrView{};
  *ok = true;
  return StrView_Dup(arena, SV(resolved));
#endif
}

static bool Fs_NextSegment(StrView s, u32* pos, StrView* seg);

static bool Fs_PathHasNul(StrView path) {
  for (u32 i = 0; i < path.Length; i++)
    if (path.Data[i] == '\0') return true;
  return false;
}

static void Fs_PopPermissionComponent(StrBuf* path) {
  u32 rootLength = Fs_RootLength(StrBuf_View(path));
  u32 end = path->Length;
  while (end > rootLength && Fs_IsSep(path->Data[end - 1])) end--;
  if (end <= rootLength) {
    path->Length = rootLength;
    path->Data[path->Length] = '\0';
    return;
  }
  u32 slash = end;
  while (slash > rootLength && !Fs_IsSep(path->Data[slash - 1])) slash--;
  if (slash <= rootLength) {
    path->Length = rootLength;
  } else {
    path->Length = slash;
  }
  path->Data[path->Length] = '\0';
}

static bool Fs_IsDot(StrView segment) {
  return StrView_EqCStr(segment, ".");
}

static bool Fs_IsDotDot(StrView segment) {
  return StrView_EqCStr(segment, "..");
}

bool Fs_PathContained(StrView root, StrView path) {
  if (root.Length == 0 || path.Length == 0) return false;
  u32 rootLength = Fs_RootLength(root);
  u32 rootEnd = root.Length;
  while (rootEnd > rootLength && Fs_IsSep(root.Data[rootEnd - 1])) rootEnd--;
  if (rootEnd == rootLength && rootEnd > 1 &&
      Fs_IsSep(root.Data[rootEnd - 1]))
    rootEnd--;
  if (rootEnd == 0) return false;
  if (rootEnd == 1 && Fs_IsSep(root.Data[0]))
    return path.Length > 0 && Fs_IsSep(path.Data[0]);
  if (path.Length < rootEnd) return false;
  for (u32 i = 0; i < rootEnd; i++) {
    if (Fs_PathFold(root.Data[i]) != Fs_PathFold(path.Data[i])) return false;
  }
  if (path.Length == rootEnd)
    return !(rootEnd < root.Length && rootEnd <= rootLength);
  return Fs_IsSep(path.Data[rootEnd]);
}

struct FsCanonicalPermissionPath {
  StrView Path;
  bool Complete;
  bool Safe;
};

static FsCanonicalPermissionPath Fs_CanonicalizePermissionAbsolute(
    Arena* arena, StrView absolute, bool safeInput) {
  FsCanonicalPermissionPath result = {};
  if (absolute.Length == 0) return result;

  StrBuf current = StrBuf_Make(arena, absolute.Length + 16);
  u32 rootLength = Fs_RootLength(absolute);
  for (u32 i = 0; i < rootLength && i < absolute.Length; i++) {
    char c = absolute.Data[i];
    StrBuf_AppendChar(&current, Fs_IsSep(c) ? '/' : c);
  }

  bool complete = true;
  bool safe = safeInput;
  bool unresolved = false;
  u32 pos = rootLength;
  StrView segment = {};
  while (Fs_NextSegment(absolute, &pos, &segment)) {
    if (Fs_IsDot(segment)) continue;
    if (Fs_IsDotDot(segment)) {
      if (unresolved) safe = false;
      Fs_PopPermissionComponent(&current);
      continue;
    }

    if (unresolved) {
      StrView next = Fs_Join(arena, StrBuf_View(&current), segment);
      StrBuf_Clear(&current);
      StrBuf_Append(&current, next);
      continue;
    }

    StrView candidate = Fs_Join(arena, StrBuf_View(&current), segment);
    if (candidate.Length >= 4096 || Fs_PathHasNul(candidate)) {
      unresolved = true;
      complete = false;
      safe = false;
      StrBuf_Clear(&current);
      StrBuf_Append(&current, candidate);
      continue;
    }
    FsStat stat = Fs_Stat(candidate);
    if (!stat.Exists) {
      unresolved = true;
      complete = false;
      StrBuf_Clear(&current);
      StrBuf_Append(&current, candidate);
      continue;
    }

    bool existingOk = false;
    StrView canonical = Fs_CanonicalExisting(arena, candidate, &existingOk);
    if (!existingOk || canonical.Length == 0) {
      unresolved = true;
      complete = false;
      safe = false;
      StrBuf_Clear(&current);
      StrBuf_Append(&current, candidate);
      continue;
    }
    StrBuf_Clear(&current);
    StrBuf_Append(&current, canonical);
  }

  if (absolute.Length == rootLength) {
    bool existingOk = false;
    StrView canonical = Fs_CanonicalExisting(arena, absolute, &existingOk);
    if (existingOk && canonical.Length) {
      StrBuf_Clear(&current);
      StrBuf_Append(&current, canonical);
    } else {
      complete = false;
      safe = false;
    }
  }

  result.Path = StrBuf_View(&current);
  result.Complete = complete;
  result.Safe = safe;
  return result;
}

StrView Fs_PermissionPath(Arena* arena, StrView workingDirectory, StrView path) {
  if (!arena || workingDirectory.Length == 0 || path.Length == 0) return {};
  if (workingDirectory.Length > 16384 || path.Length > 16384) return {};

  bool rootSafe = true;
  StrView rootAbsolute =
      Fs_AbsoluteForPermission(arena, workingDirectory, &rootSafe);
  if (!rootAbsolute.Length) return {};

  bool targetSafe = true;
  StrView targetAbsolute = path;
  if (!Fs_PathIsAbsolute(path)) {
    if (Fs_IsDriveRelative(path)) targetSafe = false;
    targetAbsolute = Fs_Join(arena, rootAbsolute, path);
  }
  targetAbsolute =
      Fs_AbsoluteForPermission(arena, targetAbsolute, &targetSafe);
  if (!targetAbsolute.Length) return {};

  return Fs_CanonicalizePermissionAbsolute(arena, targetAbsolute, targetSafe).Path;
}

StrView Fs_Parent(StrView path) {
  u32 rootLen = Fs_RootLength(path);
  u32 end = path.Length;
  while (end > rootLen && Fs_IsSep(path.Data[end - 1])) end--;
  if (end <= rootLen) return StrView{"", 0};
  i32 slash = -1;
  for (u32 i = rootLen; i < end; i++) {
    if (Fs_IsSep(path.Data[i])) slash = (i32)i;
  }
  if (slash < 0) return StrView{path.Data, rootLen};
  u32 parentEnd = (u32)slash;
  while (parentEnd > rootLen && Fs_IsSep(path.Data[parentEnd - 1])) parentEnd--;
  if (parentEnd == 0 && rootLen == 1) parentEnd = 1;
  return StrView{path.Data, parentEnd};
}

StrView Fs_Base(StrView path) {
  u32 rootLen = Fs_RootLength(path);
  u32 end = path.Length;
  while (end > rootLen && Fs_IsSep(path.Data[end - 1])) end--;
  u32 start = rootLen;
  for (u32 i = rootLen; i < end; i++) {
    if (Fs_IsSep(path.Data[i])) start = i + 1;
  }
  return StrView{path.Data + start, end - start};
}

StrView Fs_Ext(StrView path) {
  StrView base = Fs_Base(path);
  i32 dot = -1;
  for (u32 i = 0; i < base.Length; i++) {
    if (base.Data[i] == '.') dot = (i32)i;
  }
  if (dot <= 0) return StrView{"", 0};
  return StrView{base.Data + dot, base.Length - (u32)dot};
}

StrView Fs_Join(Arena* arena, StrView a, StrView b) {
  if (a.Length == 0 || Fs_PathIsAbsolute(b)) return StrView_Dup(arena, b);
  if (b.Length == 0) return StrView_Dup(arena, a);
  StrBuf out = StrBuf_Make(arena, a.Length + b.Length + 2);
  StrBuf_Append(&out, a);
  if (!Fs_IsSep(a.Data[a.Length - 1])) {
#if defined(_WIN32)
    StrBuf_AppendChar(&out, '\\');
#else
    StrBuf_AppendChar(&out, '/');
#endif
  }
  StrBuf_Append(&out, b);
  return StrBuf_View(&out);
}

StrView Fs_ToPosix(Arena* arena, StrView path) {
  StrBuf out = StrBuf_Make(arena, path.Length + 1);
  for (u32 i = 0; i < path.Length; i++) {
    char c = path.Data[i] == '\\' ? '/' : path.Data[i];
    StrBuf_AppendChar(&out, c);
  }
  return StrBuf_View(&out);
}

static u32 Fs_TrimTrailingSlashLength(StrView s) {
  u32 rootLen = Fs_RootLength(s);
  u32 n = s.Length;
  while (n > rootLen && n > 0 && s.Data[n - 1] == '/') n--;
  return n;
}

static bool Fs_PathPrefixEq(StrView a, StrView b, u32 n) {
  if (a.Length < n || b.Length < n) return false;
#if defined(_WIN32)
  return StrView_EqInsensitiveAscii(StrView{a.Data, n}, StrView{b.Data, n});
#else
  return StrView_Eq(StrView{a.Data, n}, StrView{b.Data, n});
#endif
}

StrView Fs_Relativize(Arena* arena, StrView root, StrView path) {
  StrView r = Fs_ToPosix(arena, root);
  StrView p = Fs_ToPosix(arena, path);
  u32 rn = Fs_TrimTrailingSlashLength(r);
  if (p.Length == rn && Fs_PathPrefixEq(p, r, rn)) return SVL(".");
  if (p.Length > rn && Fs_PathPrefixEq(p, r, rn) && (rn == 0 || p.Data[rn] == '/')) {
    u32 start = rn;
    while (start < p.Length && p.Data[start] == '/') start++;
    return StrView{p.Data + start, p.Length - start};
  }
  return p;
}

static bool Fs_Error(StrBuf* err, const char* operation, StrView path, u32 code = 0) {
  if (err) {
    StrBuf_AppendCStr(err, operation);
    if (path.Length) {
      StrBuf_AppendCStr(err, ": ");
      StrBuf_Append(err, path);
    }
    if (code) {
      StrBuf_AppendCStr(err, " (OS error ");
      StrBuf_AppendU64(err, code);
      StrBuf_AppendChar(err, ')');
    }
  }
  return false;
}

static bool Fs_Cancelled(volatile i32* abort, StrBuf* err) {
  if (!abort || !Atomic_LoadI32(abort)) return false;
  Fs_Error(err, "Filesystem traversal cancelled", StrView{});
  return true;
}

bool Fs_ForEachEntry(Arena* scratch, StrView dir, volatile i32* abort, StrBuf* err,
                     FsEntryVisitor visit, void* user) {
  if (dir.Length > 4090 || Fs_PathHasNul(dir))
    return Fs_Error(err, "Invalid or overlong directory path", dir);
  if (Fs_Cancelled(abort, err)) return false;
  bool ok = true;
#if defined(_WIN32)
  usize mark = scratch->Used;
  StrBuf pattern = StrBuf_Make(scratch, dir.Length + 3);
  StrBuf_Append(&pattern, dir);
  if (pattern.Length == 0 || !Fs_IsSep(pattern.Data[pattern.Length - 1])) StrBuf_AppendChar(&pattern, '\\');
  StrBuf_AppendChar(&pattern, '*');
  wchar_t* native = ArenaPushArray(scratch, wchar_t, 4096);
  if (!Win32_Path(StrBuf_View(&pattern), native, 4096)) {
    u32 code = GetLastError();
    ArenaRestore(scratch, mark);
    return Fs_Error(err, "Invalid UTF-8 directory path", dir, code);
  }
  WIN32_FIND_DATAW fd = {};
  HANDLE h = FindFirstFileW(native, &fd);
  if (h == INVALID_HANDLE_VALUE) {
    DWORD code = GetLastError();
    ArenaRestore(scratch, mark);
    if (code == ERROR_FILE_NOT_FOUND && Fs_IsDir(dir)) return true;
    return Fs_Error(err, "Cannot list directory", dir, code);
  }
  const u32 nameCapacity = MAX_PATH * 3 + 1;
  char* name = ArenaPushArray(scratch, char, nameCapacity);
  for (;;) {
    if (Fs_Cancelled(abort, err)) { ok = false; break; }
    int units = lstrlenW(fd.cFileName);
    int bytes = units ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, fd.cFileName, units,
                                            name, (int)nameCapacity - 1, nullptr, nullptr)
                      : 0;
    if (bytes <= 0) {
      ok = Fs_Error(err, "Cannot encode directory entry as UTF-8", dir, GetLastError());
      break;
    }
    name[bytes] = 0;
    StrView entryName = {name, (u32)bytes};
    if (!StrView_Eq(entryName, SVL(".")) && !StrView_Eq(entryName, SVL(".."))) {
      ULARGE_INTEGER sz;
      sz.LowPart = fd.nFileSizeLow;
      sz.HighPart = fd.nFileSizeHigh;
      FsEntry e = {};
      e.Name = entryName;
      e.IsDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      e.Size = sz.QuadPart;
      e.IsSymlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
      e.IsRegular = !e.IsDir && !e.IsSymlink &&
                    !(fd.dwFileAttributes & FILE_ATTRIBUTE_DEVICE);
      if (!visit(user, e)) break;
    }
    if (!FindNextFileW(h, &fd)) {
      DWORD code = GetLastError();
      if (code != ERROR_NO_MORE_FILES)
        ok = Fs_Error(err, "Cannot read directory", dir, code);
      break;
    }
  }
  if (!FindClose(h) && ok)
    ok = Fs_Error(err, "Cannot close directory", dir, GetLastError());
#else
  usize mark = scratch->Used;
  DIR* d = opendir(StrView_DupCStr(scratch, dir));
  ArenaRestore(scratch, mark);
  if (!d) return Fs_Error(err, "Cannot list directory", dir, (u32)errno);
  for (;;) {
    if (Fs_Cancelled(abort, err)) { ok = false; break; }
    errno = 0;
    struct dirent* de = readdir(d);
    if (!de) {
      if (errno) ok = Fs_Error(err, "Cannot read directory", dir, (u32)errno);
      break;
    }
    StrView name = SV(de->d_name);
    if (StrView_Eq(name, SVL(".")) || StrView_Eq(name, SVL(".."))) continue;
    struct stat st = {};
    if (fstatat(dirfd(d), de->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
      u32 code = (u32)errno;
      ok = Fs_Error(err, "Cannot stat directory entry", Fs_Join(scratch, dir, name), code);
      break;
    }
    FsEntry e = {};
    e.Name = name;
    e.IsDir = S_ISDIR(st.st_mode) != 0;
    e.Size = st.st_size > 0 ? (u64)st.st_size : 0;
    e.IsSymlink = S_ISLNK(st.st_mode) != 0;
    e.IsRegular = S_ISREG(st.st_mode) != 0;
    if (!visit(user, e)) break;
  }
  if (closedir(d) != 0 && ok)
    ok = Fs_Error(err, "Cannot close directory", dir, (u32)errno);
#endif
  return ok;
}

struct FsListState {
  Arena* Arena;
  Array<FsEntry>* Entries;
  bool Overflow;
};

static bool Fs_ListVisit(void* user, const FsEntry& entry) {
  FsListState* state = (FsListState*)user;
  if (state->Entries->Count >= 1000000) {
    state->Overflow = true;
    return false;
  }
  FsEntry copy = entry;
  copy.Name = StrView_Dup(state->Arena, entry.Name);
  Array_Push(state->Entries, copy);
  return true;
}

Array<FsEntry> Fs_ListDir(Arena* arena, StrView dir, bool* ok) {
  Array<FsEntry> entries = Array_Make<FsEntry>(arena, 16);
  FsListState state = {arena, &entries, false};
  bool listed = Fs_ForEachEntry(arena, dir, nullptr, nullptr, Fs_ListVisit, &state) &&
                !state.Overflow;
  if (ok) *ok = listed;
  return entries;
}

static bool Fs_HasSlash(StrView s) {
  for (u32 i = 0; i < s.Length; i++)
    if (s.Data[i] == '/') return true;
  return false;
}

// Windows splits on both separators, else 8.3 names and junctions above a
// missing leaf stay unresolved.
static bool Fs_IsSegmentSep(char c) {
#if defined(_WIN32)
  return Fs_IsSep(c);
#else
  return c == '/';
#endif
}

static bool Fs_NextSegment(StrView s, u32* pos, StrView* seg) {
  if (*pos > s.Length) return false;
  u32 start = *pos;
  while (start < s.Length && Fs_IsSegmentSep(s.Data[start])) start++;
  if (start >= s.Length) {
    *pos = s.Length + 1;
    return false;
  }
  u32 end = start;
  while (end < s.Length && !Fs_IsSegmentSep(s.Data[end])) end++;
  *seg = StrView{s.Data + start, end - start};
  *pos = end + 1;
  return true;
}

static bool Fs_RelFromBase(StrView base, StrView rel, StrView* out) {
  while (base.Length > 1 && base.Data[base.Length - 1] == '/') base.Length--;
  if (base.Length == 0) {
    *out = rel;
    return true;
  }
  if (rel.Length <= base.Length) return false;
  if (!Fs_PathPrefixEq(rel, base, base.Length)) return false;
  u32 start = base.Length;
  if (base.Data[base.Length - 1] != '/') {
    if (rel.Data[start] != '/') return false;
    start++;
  }
  *out = StrView{rel.Data + start, rel.Length - start};
  return true;
}

static bool Fs_IgnoreMatches(const FsIgnorePattern& p, StrView relPath, bool isDir,
                             bool* matched) {
  *matched = false;
  if (p.DirOnly && !isDir) return true;
  StrView rel = {};
  if (!Fs_RelFromBase(p.BaseRel, relPath, &rel)) return true;
  if (!p.Anchored && !Fs_HasSlash(p.Pattern)) rel = Fs_Base(rel);
  return Glob_MatchChecked(p.Pattern, rel, false, matched);
}

bool Fs_IsIgnored(const Array<FsIgnorePattern>* patterns, StrView relPath, bool isDir) {
  // Test ancestors separately: a file negation cannot reopen a pruned directory.
  for (u32 end = 0; end <= relPath.Length; end++) {
    if (end != relPath.Length && relPath.Data[end] != '/') continue;
    if (!end) continue;
    bool ignored = false;
    for (u32 i = 0; i < patterns->Count; i++) {
      bool matched = false;
      if (Fs_IgnoreMatches(patterns->Data[i], StrView{relPath.Data, end},
                           end < relPath.Length || isDir, &matched) && matched)
        ignored = !patterns->Data[i].Negated;
    }
    if (ignored) return true;
  }
  return false;
}

static StrView Fs_TrimLine(StrView s) {
  if (s.Length && s.Data[s.Length - 1] == '\r') s.Length--;
  while (s.Length && s.Data[s.Length - 1] == ' ') {
    u32 backslashes = 0;
    for (u32 i = s.Length - 1; i && s.Data[i - 1] == '\\'; i--) backslashes++;
    if (backslashes % 2) break;
    s.Length--;
  }
  return s;
}

static bool Fs_ReadIgnoreFile(Arena* arena, StrView path, StrView* content,
                              volatile i32* abort, StrBuf* err) {
  *content = StrView{};
#if defined(_WIN32)
  wchar_t native[4096];
  if (!Win32_Path(path, native, 4096))
    return Fs_Error(err, "Invalid UTF-8 ignore file path", path, GetLastError());
  DWORD attrs = GetFileAttributesW(native);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    DWORD code = GetLastError();
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) return true;
    return Fs_Error(err, "Cannot stat ignore file", path, code);
  }
  if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE))
    return Fs_Error(err, "Ignore file is not a regular file", path);
#else
  const char* native = StrView_DupCStr(arena, path);
  struct stat st = {};
  if (lstat(native, &st) != 0) {
    if (errno == ENOENT) return true;
    return Fs_Error(err, "Cannot stat ignore file", path, (u32)errno);
  }
  if (S_ISLNK(st.st_mode) && stat(native, &st) != 0)
    return Fs_Error(err, "Cannot stat ignore file target", path, (u32)errno);
  if (!S_ISREG(st.st_mode)) return Fs_Error(err, "Ignore file is not a regular file", path);
#endif
  FILE* f = nullptr;
  if (File_Open(arena, path, "rb", &f) != FileIoResult::Success)
    return Fs_Error(err, "Cannot open ignore file", path, (u32)errno);
  StrBuf out = StrBuf_Make(arena, 1024);
  char buf[1024];
  bool ok = true;
  for (;;) {
    if (Fs_Cancelled(abort, err)) { ok = false; break; }
    size_t n = fread(buf, 1, sizeof(buf), f);
    if (n > 0) StrBuf_Append(&out, StrView{buf, (u32)n});
    if (ferror(f)) { ok = Fs_Error(err, "Cannot read ignore file", path, (u32)errno); break; }
    if (out.Length > 1024u * 1024u) {
      ok = Fs_Error(err, "Ignore file exceeds 1 MiB limit", path);
      break;
    }
    if (n < sizeof(buf)) break;
  }
  if (fclose(f) != 0 && ok) ok = Fs_Error(err, "Cannot close ignore file", path, (u32)errno);
  if (ok) *content = StrBuf_View(&out);
  return ok;
}

static bool Fs_LoadIgnoreFileChecked(Arena* arena, Array<FsIgnorePattern>* patterns, StrView dirAbs,
                                     StrView dirRel, StrView fileName,
                                     volatile i32* abort, StrBuf* err) {
  StrView path = Fs_Join(arena, dirAbs, fileName);
  StrView content = {};
  if (!Fs_ReadIgnoreFile(arena, path, &content, abort, err)) return false;
  if (!content.Data) return true;
  u32 added = 0;
  u32 start = 0;
  for (u32 i = 0; i <= content.Length; i++) {
    if (i != content.Length && content.Data[i] != '\n') continue;
    StrView line = Fs_TrimLine(StrView{content.Data + start, i - start});
    start = i + 1;
    if (line.Length == 0 || line.Data[0] == '#') continue;
    FsIgnorePattern p = {};
    p.BaseRel = dirRel;
    if (line.Data[0] == '!') {
      p.Negated = true;
      line.Data++;
      line.Length--;
    }
    if (!line.Length) continue;
    if (line.Data[0] == '/') {
      p.Anchored = true;
      line.Data++;
      line.Length--;
    }
    if (line.Length && line.Data[line.Length - 1] == '/') {
      p.DirOnly = true;
      line.Length--;
    }
    if (line.Length == 0) continue;
    if (line.Length > 16384 || ++added > 4096)
      return Fs_Error(err, "Ignore rule length/count limit exceeded", path);
    if (Fs_PathHasNul(line)) return Fs_Error(err, "NUL in ignore rule", path);
    p.Pattern = line;
    Array_Push(patterns, p);
  }
  return true;
}

void Fs_LoadIgnoreFile(Arena* arena, Array<FsIgnorePattern>* patterns, StrView dirAbs,
                       StrView dirRel, StrView fileName) {
  Fs_LoadIgnoreFileChecked(arena, patterns, dirAbs, dirRel, fileName, nullptr, nullptr);
}
