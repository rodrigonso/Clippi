#include "term/screen.h"

#include <string.h>

namespace {

void EmitUint(StrBuf* b, u32 v) { StrBuf_AppendU64(b, v); }

void EmitCup(StrBuf* b, u16 x, u16 y) {
  StrBuf_AppendCStr(b, "\x1b[");
  EmitUint(b, (u32)y + 1);
  StrBuf_AppendChar(b, ';');
  EmitUint(b, (u32)x + 1);
  StrBuf_AppendChar(b, 'H');
}

void EmitColor(StrBuf* b, bool bg, Color c, bool trueColor) {
  ColorKind kind = Color_Kind(c);
  if (kind == ColorKind::Default) return;
  if (kind == ColorKind::Rgb && trueColor) {
    StrBuf_AppendCStr(b, bg ? ";48;2;" : ";38;2;");
    EmitUint(b, Color_R(c));
    StrBuf_AppendChar(b, ';');
    EmitUint(b, Color_G(c));
    StrBuf_AppendChar(b, ';');
    EmitUint(b, Color_B(c));
    return;
  }
  StrBuf_AppendCStr(b, bg ? ";48;5;" : ";38;5;");
  EmitUint(b, Color_ToXterm256(c));
}

void EmitSgr(StrBuf* b, Style st, bool trueColor) {
  StrBuf_AppendCStr(b, "\x1b[0");
  if (st.Attr & ATTR_BOLD) StrBuf_AppendCStr(b, ";1");
  if (st.Attr & ATTR_DIM) StrBuf_AppendCStr(b, ";2");
  if (st.Attr & ATTR_ITALIC) StrBuf_AppendCStr(b, ";3");
  if (st.Attr & ATTR_UNDERLINE) StrBuf_AppendCStr(b, ";4");
  if (st.Attr & ATTR_REVERSE) StrBuf_AppendCStr(b, ";7");
  if (st.Attr & ATTR_STRIKE) StrBuf_AppendCStr(b, ";9");
  EmitColor(b, false, st.Fg, trueColor);
  EmitColor(b, true, st.Bg, trueColor);
  StrBuf_AppendChar(b, 'm');
}

void EmitUtf8(StrBuf* b, u32 cp) {
  if (cp == 0) {
    StrBuf_AppendChar(b, ' ');
    return;
  }
  StrBuf_AppendUtf8(b, cp);
}

}
void Screen_Init(Screen* s, Arena* mem, ScreenWriter w, void* user, bool trueColor) {
  memset(s, 0, sizeof(*s));
  s->Mem = mem;
  s->Write = w;
  s->WriteUser = user;
  s->TrueColor = trueColor;
  s->CursorVisible = true;
}

void Screen_Resize(Screen* s, u16 cols, u16 rows) {
  if (cols == 0) cols = 1;
  if (rows == 0) rows = 1;
  if (s->Front && s->Back && s->Cols == cols && s->Rows == rows) return;
  u32 need = (u32)cols * rows;
  if (need > s->Cap || !s->Front) {
    s->Front = (Cell*)ArenaAlloc(s->Mem, need * sizeof(Cell), alignof(Cell));
    s->Back = (Cell*)ArenaAlloc(s->Mem, need * sizeof(Cell), alignof(Cell));
    s->Cap = need;
  }
  s->Cols = cols;
  s->Rows = rows;
  memset(s->Back, 0, need * sizeof(Cell));
  s->ForceRepaint = true;
}

void Screen_BeginFrame(Screen* s) { memset(s->Back, 0, (u32)s->Cols * s->Rows * sizeof(Cell)); }

static void ClearWideOverlap(Screen* s, u16 x, u16 y) {
  u32 idx = (u32)y * s->Cols + x;
  if (s->Back[idx].Ch == CELL_CONT && x > 0) s->Back[idx - 1].Ch = 0;
  if ((u16)(x + 1) < s->Cols && s->Back[idx + 1].Ch == CELL_CONT) s->Back[idx + 1].Ch = 0;
}

u32 Screen_PutChar(Screen* s, u16 x, u16 y, u32 cp, Style st) {
  if (x >= s->Cols || y >= s->Rows) return 1;
  if (cp != 0 && Utf8IsControl(cp)) cp = 0xFFFD;
  u32 w = CharCellWidth(cp);
  ClearWideOverlap(s, x, y);
  u32 idx = (u32)y * s->Cols + x;
  s->Back[idx].Ch = cp;
  s->Back[idx].St = st;
  if (w == 2 && (u16)(x + 1) < s->Cols) {
    ClearWideOverlap(s, (u16)(x + 1), y);
    s->Back[idx + 1].Ch = CELL_CONT;
    s->Back[idx + 1].St = st;
  }
  return w;
}

u16 Screen_PutText(Screen* s, u16 x, u16 y, StrView utf8, Style st, u16 maxXExclusive) {
  if (maxXExclusive > s->Cols) maxXExclusive = s->Cols;
  u32 i = 0;
  while (i < utf8.Length && x < maxXExclusive) {
    u32 cp = Utf8Decode(utf8, &i);
    u32 w = CharCellWidth(cp);
    if ((u32)x + w > maxXExclusive) break;
    Screen_PutChar(s, x, y, cp, st);
    x = (u16)(x + w);
  }
  return x;
}

void Screen_Fill(Screen* s, u16 x0, u16 y0, u16 x1, u16 y1, Style st) {
  if (!s->Cols || !s->Rows) return;
  if (x1 >= s->Cols) x1 = (u16)(s->Cols - 1);
  if (y1 >= s->Rows) y1 = (u16)(s->Rows - 1);
  if (x0 > x1 || y0 > y1) return;
  for (u16 y = y0; y <= y1 && y < s->Rows; y++) {
    ClearWideOverlap(s, x0, y);
    if (x1 != x0) ClearWideOverlap(s, x1, y);
    for (u16 x = x0; x <= x1 && x < s->Cols; x++) {
      u32 idx = (u32)y * s->Cols + x;
      s->Back[idx].Ch = 0;
      s->Back[idx].St = st;
    }
  }
}

void Screen_SetCursor(Screen* s, bool visible, u16 x, u16 y) {
  s->CursorVisible = visible;
  s->CursorX = x;
  s->CursorY = y;
}

void Screen_Flush(Screen* s) {
  if (!s->OutInit) {
    s->Out = StrBuf_Make(s->Mem, (u32)s->Cols * s->Rows * 4 + 256);
    s->OutInit = true;
  }
  StrBuf* b = &s->Out;
  StrBuf_Clear(b);
  StrBuf_AppendCStr(b, "\x1b[?2026h");

  if (s->ForceRepaint) {
    StrBuf_AppendCStr(b, "\x1b[2J");
    memset(s->Front, 0, (u32)s->Cols * s->Rows * sizeof(Cell));
    s->ForceRepaint = false;
  }

  bool penValid = false;
  Style pen = StyleDefault();

  for (u16 y = 0; y < s->Rows; y++) {
    Cell* fb = s->Front + (u32)y * s->Cols;
    Cell* bb = s->Back + (u32)y * s->Cols;

    i32 minx = -1, maxx = -1;
    for (u16 x = 0; x < s->Cols; x++) {
      if (!CellEq(fb[x], bb[x])) {
        if (minx < 0) minx = x;
        maxx = x;
      }
    }
    if (minx < 0) continue;

    if (bb[minx].Ch == CELL_CONT && minx > 0) minx--;
    while ((u16)(maxx + 1) < s->Cols && bb[maxx + 1].Ch == CELL_CONT) maxx++;

    EmitCup(b, (u16)minx, y);
    for (i32 x = minx; x <= maxx; x++) {
      Cell c = bb[x];
      if (c.Ch == CELL_CONT) continue;
      if (!penValid || !StyleEq(pen, c.St)) {
        EmitSgr(b, c.St, s->TrueColor);
        pen = c.St;
        penValid = true;
      }
      EmitUtf8(b, c.Ch);
    }
    for (i32 x = minx; x <= maxx; x++) fb[x] = bb[x];
  }

  if (penValid) StrBuf_AppendCStr(b, "\x1b[0m");

  if (s->CursorVisible) {
    EmitCup(b, s->CursorX, s->CursorY);
    StrBuf_AppendCStr(b, "\x1b[?25h");
  } else {
    StrBuf_AppendCStr(b, "\x1b[?25l");
  }

  StrBuf_AppendCStr(b, "\x1b[?2026l");
  if (b->Length && s->Write) s->Write(s->WriteUser, b->Data, b->Length);
}

Cell Screen_BackAt(const Screen* s, u16 x, u16 y) {
  if (x >= s->Cols || y >= s->Rows) return Cell{0, StyleDefault()};
  return s->Back[(u32)y * s->Cols + x];
}

Cell Screen_FrontAt(const Screen* s, u16 x, u16 y) {
  if (x >= s->Cols || y >= s->Rows) return Cell{0, StyleDefault()};
  return s->Front[(u32)y * s->Cols + x];
}
