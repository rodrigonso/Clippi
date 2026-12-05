#pragma once
#include "tui/linemodel.h"

struct MarkdownPalette {
  u8 Heading;
  u8 Code;
  u8 Link;
  u8 LinkUrl;
  u8 CodeBlock;
  u8 CodeBlockBorder;
  u8 Quote;
  u8 QuoteBorder;
  u8 Hr;
  u8 ListBullet;
  u8 TableBorder;
};

const MarkdownPalette& Markdown_DefaultPalette();

struct MarkdownOpts {
  u16 Width;
  bool Color;
  u8 Accent;
};

inline MarkdownOpts MarkdownOpts_Make(u16 width, bool color, u8 accent = 0) {
  MarkdownOpts opts;
  opts.Width = width ? width : 80;
  opts.Color = color;
  opts.Accent = accent;
  return opts;
}

void Markdown_Render(Arena* a, StrView md, Array<SpanLine>* out, MarkdownOpts opts);

void Markdown_Inline(Arena* a, StrView line, Style base, Array<Span>* out,
                     bool color = true);

u32 Markdown_FindStableSplit(StrView md, u32 fromOffset);
