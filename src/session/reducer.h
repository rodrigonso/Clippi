#pragma once

#include "session/entry.h"

struct SessionReduction {
  const SessionRecord* Records;
  u32 RecordCount;
  DurableIdIndex Index;
  DurableId HeadId;
  bool HeadIsSet;

  StrView Provider;
  StrView Model;
  StrView ThinkingLevel;
  Array<StrView> ToolNames;
};

SessionResult SessionReducer_Reduce(Arena* arena, const SessionRecord* records, u32 count,
                                    SessionReduction* out);

SessionResult SessionReducer_ValidateAppend(const SessionReduction* reduction,
                                            const SessionRecord* candidate,
                                            const SessionRecord* pending = nullptr,
                                            u32 pendingCount = 0);

void SessionReducer_Fold(SessionReduction* reduction, const SessionRecord* records, u32 count);

SessionResult SessionReducer_Ancestry(const SessionReduction* reduction, Arena* arena,
                                      DurableId headId,
                                      Array<const SessionRecord*>* outBranch);

SessionResult SessionReducer_Context(Arena* arena, const SessionReduction* reduction,
                                     DurableId headId, Array<Message>* outMessages);

SessionResult SessionReducer_ContextThrough(Arena* arena, const SessionReduction* reduction,
                                            DurableId headId, DurableId throughId,
                                            Array<Message>* outMessages);

SessionResult SessionRecords_Validate(const SessionRecord* records, u32 count);
