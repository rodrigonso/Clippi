#pragma once

#include "base/arena.h"
#include "base/array.h"
#include "base/str.h"

// journal.jsonl is written by Clippi, never the model.

constexpr u32 MEMORY_INDEX_MAX_BYTES = 4 * 1024;

struct WikiLocation {
  StrView Repository;
  StrView Root;
  StrView Pages;
  StrView Journal;
  StrView DreamDir;
};

StrView Wiki_DefaultStore(Arena* arena);

bool Wiki_Locate(Arena* arena, StrView store, StrView workingDirectory,
                 WikiLocation* out);

struct MemoryStats {
  u32 FileCount;
  u64 TotalBytes;
  bool HasIndex;
  u64 IndexBytes;
};

void Wiki_CountPages(Arena* arena, StrView pagesDir, MemoryStats* out);

void Wiki_AppendPromptBlock(Arena* arena, StrBuf* out, StrView pagesDir);

enum class WikiJournalKind : u8 { Unknown, Session, Dream };

struct WikiJournalEntry {
  WikiJournalKind Kind;
  u64 TimeMs;
  StrView SessionId;
  StrView ProjectKey;
  StrView WorkingDirectory;
  StrView TranscriptPath;
  StrView Status;
  u32 PagesChanged;
};

bool WikiJournal_Append(Arena* scratch, StrView journalPath,
                        const WikiJournalEntry* entry);

// `*outEnd` follows the last complete line; a partial line is read next time.
void WikiJournal_Read(Arena* arena, StrView journalPath, u64 offset,
                      Array<WikiJournalEntry>* out, u64* outEnd);
