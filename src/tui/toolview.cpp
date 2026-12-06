#include "tui/toolview.h"

#include <string.h>

#include "json/json.h"
#include "term/cell.h"
#include "term/sanitize.h"

namespace {

const u32 TOOL_LABEL_MAX_BYTES = 32;
const u32 TOOL_SUMMARY_MAX_BYTES = 240;
const u32 TOOL_ANSWER_MAX_BYTES = 60;
const u32 TOOL_ARGS_PREVIEW_BYTES = 160;
const usize TOOL_PARSE_SCRATCH_BASE = (usize)64 * 1024;
const usize TOOL_PARSE_SCRATCH_SCALE = 16;

bool Eq(StrView s, const char* text) { return StrView_EqCStr(s, text); }

void AppendFlat(Arena* scratch, StrBuf* out, StrView text, u32 maxBytes) {
  StrBuf clean = StrBuf_Make(scratch, text.Length + 1);
  Sanitize_Display(&clean, text);
  bool pendingSpace = false;
  u32 i = 0;
  while (i < clean.Length) {
    u32 next = i;
    u32 cp = Utf8Decode(StrBuf_View(&clean), &next);
    if (cp == '\n') {
      pendingSpace = out->Length != 0;
      i = next;
      continue;
    }
    if (pendingSpace && cp != ' ') {
      if (out->Length >= maxBytes) break;
      StrBuf_AppendChar(out, ' ');
    }
    pendingSpace = false;
    u32 byteCount = next - i;
    if (out->Length + byteCount > maxBytes) break;
    StrBuf_Append(out, StrView{clean.Data + i, byteCount});
    i = next;
  }
}

void AppendQuoted(Arena* scratch, StrBuf* b, StrView text) {
  StrBuf_AppendChar(b, '"');
  AppendFlat(scratch, b, text, TOOL_SUMMARY_MAX_BYTES);
  StrBuf_AppendChar(b, '"');
}

void AppendCount(StrBuf* b, u32 count, const char* singular, const char* plural) {
  StrBuf_AppendU64(b, count);
  StrBuf_AppendChar(b, ' ');
  StrBuf_AppendCStr(b, count == 1 ? singular : plural);
}

bool IsNoticeLine(StrView line) {
  if (line.Length < 2 || line.Data[0] != '[') return false;
  return StrView_Contains(line, "limit reached") || StrView_Contains(line, "Showing lines") ||
         StrView_Contains(line, "more lines in file") || StrView_Contains(line, "exceeds") ||
         StrView_StartsWith(line, SVL("[meter]"));
}

StrView PayloadBeforeNotice(StrView text) {
  for (u32 i = 0; i + 2 < text.Length; i++) {
    if (text.Data[i] != '\n' || text.Data[i + 1] != '\n' || text.Data[i + 2] != '[') continue;
    u32 end = i + 2;
    while (end < text.Length && text.Data[end] != '\n') end++;
    if (IsNoticeLine(StrView{text.Data + i + 2, end - (i + 2)})) return StrView{text.Data, i};
  }
  return text;
}

u32 CountLines(StrView text) {
  if (text.Length == 0) return 0;
  u32 count = 0;
  u32 i = 0;
  while (i < text.Length) {
    while (i < text.Length && text.Data[i] != '\n') i++;
    count++;
    if (i >= text.Length) break;
    i++;
  }
  return count;
}

u64 ShellNoticeTotal(StrView notice) {
  if (!StrView_StartsWith(notice, SVL("[Showing lines "))) return 0;
  for (u32 i = 0; i + 4 <= notice.Length; i++) {
    if (memcmp(notice.Data + i, " of ", 4) != 0) continue;
    u64 total = 0;
    for (u32 j = i + 4; j < notice.Length && j < i + 4 + 19; j++) {
      char c = notice.Data[j];
      if (c < '0' || c > '9') break;
      total = total * 10 + (u64)(c - '0');
    }
    return total;
  }
  return 0;
}

void AppendShellSuccess(StrBuf* out, StrView result) {
  StrBuf_AppendCStr(out, "exit 0 \xc2\xb7 ");
  StrView payload = PayloadBeforeNotice(result);
  if (StrView_Eq(payload, SVL("(no output)"))) {
    StrBuf_AppendCStr(out, "no output");
    return;
  }
  u64 lines = CountLines(payload);
  if (payload.Length + 2 < result.Length) {
    u64 total = ShellNoticeTotal(
        StrView{result.Data + payload.Length + 2, result.Length - payload.Length - 2});
    if (total > lines) lines = total;
  }
  AppendCount(out, lines > 0xffffffffu ? 0xffffffffu : (u32)lines, "line", "lines");
}

void AppendShellFailure(StrBuf* out, StrView result) {
  StrView reason = result;
  for (u32 i = result.Length; i >= 2; i--) {
    if (result.Data[i - 2] != '\n' || result.Data[i - 1] != '\n') continue;
    StrView cand{result.Data + i, result.Length - i};
    if (StrView_StartsWith(cand, SVL("[meter]"))) {
      result = StrView{result.Data, i - 2};
      reason = result;
      i = result.Length + 1;
      continue;
    }
    reason = cand;
    break;
  }
  StrView exited = SVL("Command exited with code ");
  if (StrView_StartsWith(reason, exited)) {
    u32 start = exited.Length;
    u32 digits = start < reason.Length && reason.Data[start] == '-' ? start + 1 : start;
    u32 end = digits;
    while (end < reason.Length && end < digits + 20 && reason.Data[end] >= '0' &&
           reason.Data[end] <= '9')
      end++;
    if (end > digits) {
      StrBuf_AppendCStr(out, "exit ");
      StrBuf_Append(out, StrView{reason.Data + start, end - start});
      return;
    }
  }
  if (StrView_StartsWith(reason, SVL("Command timed out")))
    StrBuf_AppendCStr(out, "timed out");
  else if (StrView_StartsWith(reason, SVL("Command cancelled")))
    StrBuf_AppendCStr(out, "cancelled");
  else
    StrBuf_AppendCStr(out, "failed");
}

void InitUnknown(Arena* scratch, ToolView* view, StrView args) {
  view->Kind = ToolViewKind::Unknown;
  view->Marker = SVL(">");
  u32 n = args.Length < TOOL_ARGS_PREVIEW_BYTES ? args.Length : TOOL_ARGS_PREVIEW_BYTES;
  while (n < args.Length && n > 0 && Utf8IsContinuation(args.Data[n])) n--;
  AppendFlat(scratch, &view->Detail, StrView{args.Data, n}, TOOL_SUMMARY_MAX_BYTES);
  if (n < args.Length) StrBuf_AppendCStr(&view->Detail, "...");
}

void InitParsed(Arena* arena, Arena* scratch, ToolView* view, StrView name, StrView argsJson) {
  *view = {};
  view->Detail = StrBuf_Make(arena, 128);
  view->Outcome = StrBuf_Make(arena, 48);

  StrBuf jsonText = StrBuf_Make(scratch, argsJson.Length + 1);
  StrBuf_Append(&jsonText, argsJson);
  JsonValue* args = Json_Parse(scratch, StrBuf_View(&jsonText));
  if (!Json_IsObject(args)) {
    InitUnknown(scratch, view, argsJson);
    return;
  }

  if (Eq(name, "shell")) {
    view->Kind = ToolViewKind::Shell;
    view->Marker = SVL("$");
    AppendFlat(scratch, &view->Detail, Json_GetStr(args, "command"), TOOL_SUMMARY_MAX_BYTES);
    return;
  }

  if (Eq(name, "persistent_shell")) {
    view->Kind = ToolViewKind::Unknown;
    view->Marker = SVL("$");
    StrView action = Json_GetStr(args, "action");
    AppendFlat(scratch, &view->Detail, action, TOOL_SUMMARY_MAX_BYTES);
    StrView sid = Json_GetStr(args, "session_id");
    StrView cmd = Json_GetStr(args, "command");
    if (sid.Length) {
      StrBuf_AppendChar(&view->Detail, ' ');
      AppendFlat(scratch, &view->Detail, sid, TOOL_SUMMARY_MAX_BYTES);
    } else if (cmd.Length) {
      StrBuf_AppendChar(&view->Detail, ' ');
      AppendFlat(scratch, &view->Detail, cmd, TOOL_SUMMARY_MAX_BYTES);
    } else if (Eq(action, "wait_any")) {
      JsonValue* sids = Json_Get(args, "session_ids");
      if (Json_IsArray(sids) && sids->Count > 0) {
        StrBuf joined = StrBuf_Make(scratch, 64);
        for (u32 i = 0; i < sids->Count; i++) {
          if (!sids->Items[i] || sids->Items[i]->Kind != JsonKind::String)
            continue;
          if (joined.Length) StrBuf_AppendChar(&joined, ',');
          StrBuf_Append(&joined, sids->Items[i]->Str);
        }
        if (joined.Length) {
          StrBuf_AppendChar(&view->Detail, ' ');
          AppendFlat(scratch, &view->Detail, StrBuf_View(&joined),
                     TOOL_SUMMARY_MAX_BYTES);
        }
      }
    }
    return;
  }

  if (Eq(name, "ask_user")) {
    view->Kind = ToolViewKind::Ask;
    view->Marker = SVL("?");
    StrView question = Json_GetStr(args, "question");
    if (question.Length) {
      AppendQuoted(scratch, &view->Detail, question);
    } else if (Json_GetStr(args, "permission_request_id").Length) {
      StrBuf_AppendCStr(&view->Detail, "permission request");
      view->CountHint = 1;
    }
    return;
  }

  InitUnknown(scratch, view, argsJson);
}

void AppendAskOutcome(StrBuf* out, StrView result, bool permission) {
  if (permission) {
    if (StrView_StartsWith(result, SVL("Permission granted")))
      StrBuf_AppendCStr(out, "granted");
    else if (StrView_StartsWith(result, SVL("Permission denied")))
      StrBuf_AppendCStr(out, "denied");
    else
      StrBuf_AppendCStr(out, "completed");
    return;
  }
  Arena scratch = ArenaCreate((usize)result.Length * TOOL_PARSE_SCRATCH_SCALE +
                              TOOL_PARSE_SCRATCH_BASE);
  StrView answer = StrView_Trim(result);
  StrBuf flat = StrBuf_Make(&scratch, TOOL_ANSWER_MAX_BYTES + 8);
  AppendFlat(&scratch, &flat, answer, TOOL_ANSWER_MAX_BYTES + 4);
  StrView text = StrBuf_View(&flat);
  if (text.Length > TOOL_ANSWER_MAX_BYTES) {
    u32 n = TOOL_ANSWER_MAX_BYTES;
    while (n > 0 && Utf8IsContinuation(text.Data[n])) n--;
    StrBuf_Append(out, StrView{text.Data, n});
    StrBuf_AppendCStr(out, "...");
  } else {
    StrBuf_Append(out, text);
  }
  ArenaRelease(&scratch);
}

void AppendAskFailure(StrBuf* out, StrView result) {
  if (StrView_Contains(result, "dismissed")) StrBuf_AppendCStr(out, "dismissed");
  else if (StrView_Contains(result, "no user is available"))
    StrBuf_AppendCStr(out, "unavailable");
  else if (StrView_StartsWith(result, SVL("cancelled"))) StrBuf_AppendCStr(out, "cancelled");
  else StrBuf_AppendCStr(out, "failed");
}

}

StrView ToolLabel_Find(const ToolLabel* labels, u32 count, StrView name) {
  for (u32 i = 0; i < count; i++)
    if (StrView_Eq(labels[i].Name, name)) return labels[i].Label;
  return {};
}

void ToolView_Init(Arena* arena, ToolView* view, StrView name, StrView argsJson,
                   StrView label) {
  usize reserve = (usize)argsJson.Length * TOOL_PARSE_SCRATCH_SCALE + TOOL_PARSE_SCRATCH_BASE;
  Arena scratch = ArenaCreate(reserve);
  InitParsed(arena, &scratch, view, name, argsJson);
  StrBuf clean = StrBuf_Make(&scratch, TOOL_LABEL_MAX_BYTES + 1);
  AppendFlat(&scratch, &clean, label.Length ? label : name, TOOL_LABEL_MAX_BYTES);
  view->Label = StrView_Dup(arena, StrBuf_View(&clean));
  ArenaRelease(&scratch);
}

void ToolView_Finish(ToolView* view, StrView result, bool isError) {
  StrBuf_Clear(&view->Outcome);
  view->OutcomeSplit = 0;
  if (isError) {
    if (view->Kind == ToolViewKind::Shell) AppendShellFailure(&view->Outcome, result);
    else if (view->Kind == ToolViewKind::Ask) AppendAskFailure(&view->Outcome, result);
    else StrBuf_AppendCStr(&view->Outcome, "failed");
    return;
  }

  switch (view->Kind) {
    case ToolViewKind::Shell:
      AppendShellSuccess(&view->Outcome, result);
      break;
    case ToolViewKind::Ask:
      AppendAskOutcome(&view->Outcome, result, view->CountHint != 0);
      break;
    case ToolViewKind::Unknown:
      StrBuf_AppendCStr(&view->Outcome, "completed");
      break;
  }
}
