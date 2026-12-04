#include "app/wiki.h"

#include <string.h>

#include "app/config_paths.h"
#include "base/file_io.h"
#include "base/sysinfo.h"
#include "json/json.h"
#include "session/metadata.h"
#include "tools/fs.h"

namespace {

constexpr u64 kMaxJournalReadBytes = (u64)8 << 20;

const StrView kJournalKinds[] = {SVL(""), SVL("session"), SVL("dream")};

}

StrView Wiki_DefaultStore(Arena* arena) { return ClippiDataPath(arena, "memory"); }

bool Wiki_Locate(Arena* arena, StrView store, StrView workingDirectory,
                 WikiLocation* out) {
  *out = {};
  if (!arena || !store.Length || !workingDirectory.Length) return false;
  StrView workTree = {};
  StrView common = Sys_GitCommonDir(arena, workingDirectory, &workTree);
  // Keyed by the git common directory, which every linked worktree shares.
  StrView identity = {};
  if (common.Length) {
    identity = Fs_RealPath(arena, common);
    bool checkout = Fs_PathEquals(Fs_Base(identity), SVL(".git"));
    if (checkout) identity = StrView_Dup(arena, Fs_Parent(identity));
    out->Repository = checkout ? identity : Fs_RealPath(arena, workTree);
  } else {
    identity = Fs_RealPath(arena, workingDirectory);
    out->Repository = identity;
  }
  out->Root = Fs_Join(arena, store, SessionProjectKey(arena, identity));
  out->Pages = Fs_Join(arena, out->Root, SVL("pages"));
  out->Journal = Fs_Join(arena, out->Root, SVL("journal.jsonl"));
  out->DreamDir = Fs_Join(arena, out->Root, SVL(".dream"));
  return true;
}

void Wiki_CountPages(Arena* arena, StrView pagesDir, MemoryStats* out) {
  *out = {};
  if (!arena || !pagesDir.Length) return;
  bool listed = false;
  Array<FsEntry> entries = Fs_ListDir(arena, pagesDir, &listed);
  if (!listed) return;
  for (u32 i = 0; i < entries.Count; i++) {
    const FsEntry& e = entries.Data[i];
    if (e.IsDir || !e.IsRegular || !StrView_EndsWith(e.Name, SVL(".md"))) continue;
    FsStat st = Fs_Stat(Fs_Join(arena, pagesDir, e.Name));
    if (!st.Exists || st.IsDir) continue;
    out->FileCount++;
    out->TotalBytes += st.Size;
    if (StrView_EqInsensitiveAscii(e.Name, SVL("INDEX.md"))) {
      out->HasIndex = true;
      out->IndexBytes = st.Size;
    }
  }
}

void Wiki_AppendPromptBlock(Arena* arena, StrBuf* out, StrView pagesDir) {
  StrView posixDir = Fs_ToPosix(arena, pagesDir);
  StrView indexPath = Fs_Join(arena, pagesDir, SVL("INDEX.md"));
  StrView indexContent = {};
  bool hasIndex = false;
  bool truncated = false;
  if (File_ReadAll(arena, indexPath, &indexContent, (u64)64 << 10) ==
      FileIoResult::Success) {
    StrView trimmed = StrView_Trim(indexContent);
    if (trimmed.Length) {
      hasIndex = true;
      if (trimmed.Length > MEMORY_INDEX_MAX_BYTES) {
        indexContent = StrView_ClampUtf8(trimmed, MEMORY_INDEX_MAX_BYTES);
        truncated = true;
      } else {
        indexContent = trimmed;
      }
    }
  }

  StrBuf_AppendCStr(out, "\n\n<memory path=\"");
  StrBuf_Append(out, posixDir);
  StrBuf_AppendCStr(out, "\">\n");
  if (hasIndex) {
    StrBuf_AppendCStr(
        out,
        "Persistent cross-session memory for this repository lives as plain "
        "Markdown files under `");
    StrBuf_Append(out, posixDir);
    StrBuf_AppendCStr(
        out,
        "`. Read or edit them directly via `shell` when relevant, keeping "
        "`INDEX.md` under 4 KB as a concise table of contents.\n\n");
    StrBuf_Append(out, indexContent);
    if (truncated) StrBuf_AppendCStr(out, "\n[INDEX.md truncated at 4 KB]");
    StrBuf_AppendChar(out, '\n');
  } else {
    StrBuf_AppendCStr(
        out,
        "Persistent cross-session memory for this repository lives as plain "
        "Markdown files under `");
    StrBuf_Append(out, posixDir);
    StrBuf_AppendCStr(
        out,
        "` (currently empty). Create `INDEX.md` (<=4 KB) and topic `.md` files "
        "via `shell` when you learn durable facts worth keeping across "
        "sessions.\n");
  }
  StrBuf_AppendCStr(out, "</memory>\n");
}

bool WikiJournal_Append(Arena* scratch, StrView journalPath,
                        const WikiJournalEntry* entry) {
  if (!scratch || !journalPath.Length || !entry ||
      entry->Kind == WikiJournalKind::Unknown)
    return false;
  usize mark = scratch->Used;
  StrBuf line = StrBuf_Make(scratch, 256);
  JsonWriter w = {};
  JsonWrite_Begin(&w, &line);
  JsonWrite_String(&w, "kind", kJournalKinds[(u32)entry->Kind]);
  JsonWrite_U64(&w, "ts", entry->TimeMs);
  if (entry->SessionId.Length) JsonWrite_String(&w, "session", entry->SessionId);
  if (entry->ProjectKey.Length) JsonWrite_String(&w, "projectKey", entry->ProjectKey);
  if (entry->WorkingDirectory.Length)
    JsonWrite_String(&w, "cwd", entry->WorkingDirectory);
  if (entry->TranscriptPath.Length)
    JsonWrite_String(&w, "transcript", entry->TranscriptPath);
  if (entry->Status.Length) JsonWrite_String(&w, "status", entry->Status);
  if (entry->Kind == WikiJournalKind::Dream)
    JsonWrite_U64(&w, "pagesChanged", entry->PagesChanged);
  JsonWrite_End(&w);
  StrBuf_AppendChar(&line, '\n');
  bool ok = Fs_MkdirP(scratch, Fs_Parent(journalPath)) &&
            File_Append(scratch, journalPath, StrBuf_View(&line)) ==
                FileIoResult::Success;
  ArenaRestore(scratch, mark);
  return ok;
}

void WikiJournal_Read(Arena* arena, StrView journalPath, u64 offset,
                      Array<WikiJournalEntry>* out, u64* outEnd) {
  *outEnd = offset;
  Arena scratch = ArenaCreate((usize)16 << 20);
  FILE* file = nullptr;
  if (File_Open(&scratch, journalPath, "rb", &file) != FileIoResult::Success) {
    ArenaRelease(&scratch);
    return;
  }
#if defined(_WIN32)
  bool ok = _fseeki64(file, 0, SEEK_END) == 0;
  i64 rawSize = ok ? _ftelli64(file) : -1;
#else
  bool ok = fseeko(file, 0, SEEK_END) == 0;
  off_t rawSize = ok ? ftello(file) : -1;
#endif
  if (!ok || rawSize < 0) {
    fclose(file);
    ArenaRelease(&scratch);
    return;
  }
  u64 fileSize = (u64)rawSize;
  // A journal shorter than the offset was replaced; start over.
  u64 startPos = offset <= fileSize ? offset : 0;
  if (startPos == fileSize) {
    *outEnd = startPos;
    fclose(file);
    ArenaRelease(&scratch);
    return;
  }
#if defined(_WIN32)
  ok = _fseeki64(file, (i64)startPos, SEEK_SET) == 0;
#else
  ok = fseeko(file, (off_t)startPos, SEEK_SET) == 0;
#endif
  if (!ok) {
    fclose(file);
    ArenaRelease(&scratch);
    return;
  }
  u64 toRead = fileSize - startPos;
  if (toRead > kMaxJournalReadBytes) toRead = kMaxJournalReadBytes;
  char* data = (char*)ArenaAlloc(&scratch, (usize)toRead + 1, 1);
  size_t got = fread(data, 1, (size_t)toRead, file);
  fclose(file);
  data[got] = '\0';

  u64 pos = 0;
  usize lineMark = scratch.Used;
  while (pos < got) {
    u64 end = pos;
    while (end < got && data[end] != '\n') end++;
    if (end >= got) break;
    StrView line = StrView_Trim(StrView{data + pos, (u32)(end - pos)});
    pos = end + 1;
    *outEnd = startPos + pos;
    ArenaRestore(&scratch, lineMark);
    JsonValue* root = line.Length ? Json_ParseCopy(&scratch, line) : nullptr;
    if (!Json_IsObject(root)) continue;
    WikiJournalEntry entry = {};
    StrView kind = Json_GetStr(root, "kind");
    for (u32 i = 1; i < sizeof(kJournalKinds) / sizeof(kJournalKinds[0]); i++)
      if (StrView_Eq(kind, kJournalKinds[i])) entry.Kind = (WikiJournalKind)i;
    if (entry.Kind == WikiJournalKind::Unknown) continue;
    i64 ts = Json_GetInt(root, "ts", 0);
    entry.TimeMs = ts > 0 ? (u64)ts : 0;
    entry.SessionId = StrView_Dup(arena, Json_GetStr(root, "session"));
    entry.ProjectKey = StrView_Dup(arena, Json_GetStr(root, "projectKey"));
    entry.WorkingDirectory = StrView_Dup(arena, Json_GetStr(root, "cwd"));
    entry.TranscriptPath = StrView_Dup(arena, Json_GetStr(root, "transcript"));
    entry.Status = StrView_Dup(arena, Json_GetStr(root, "status"));
    i64 changed = Json_GetInt(root, "pagesChanged", 0);
    entry.PagesChanged = changed > 0 ? (u32)changed : 0;
    Array_Push(out, entry);
  }
  ArenaRelease(&scratch);
}
