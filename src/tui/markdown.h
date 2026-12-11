#pragma once
#include "tui/linemodel.h"
#include "tui/theme.h"

struct MarkdownOpts {
  u16 Width;
  bool Color;
  const TuiTheme* Theme;
  bool Streaming;
};

inline MarkdownOpts MarkdownOpts_Make(u16 width, bool color,
                                      const TuiTheme* theme = nullptr,
                                      bool streaming = false) {
  MarkdownOpts opts;
  opts.Width = width ? width : 80;
  opts.Color = color;
  opts.Theme = theme;
  opts.Streaming = streaming;
  return opts;
}

void Markdown_Render(Arena* a, StrView md, Array<SpanLine>* out, MarkdownOpts opts);

void Markdown_Inline(Arena* a, StrView line, Style base, Array<Span>* out,
                     bool color = true, const TuiTheme* theme = nullptr);

u32 Markdown_FindStableSplit(StrView md, u32 fromOffset);
