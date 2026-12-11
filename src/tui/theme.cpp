#include "tui/theme.h"

#include "term/term.h"

StrView TuiThemeMode_Name(TuiThemeMode mode) {
  switch (mode) {
    case TuiThemeMode::Dark:
      return SVL("dark");
    case TuiThemeMode::Light:
      return SVL("light");
    case TuiThemeMode::Auto:
    default:
      return SVL("auto");
  }
}

bool TuiThemeMode_Parse(StrView text, TuiThemeMode* out) {
  if (!out) return false;
  if (StrView_EqInsensitiveAscii(text, SVL("auto"))) {
    *out = TuiThemeMode::Auto;
    return true;
  }
  if (StrView_EqInsensitiveAscii(text, SVL("dark"))) {
    *out = TuiThemeMode::Dark;
    return true;
  }
  if (StrView_EqInsensitiveAscii(text, SVL("light"))) {
    *out = TuiThemeMode::Light;
    return true;
  }
  return false;
}

TuiThemeKind TuiTheme_Resolve(TuiThemeMode mode) {
  if (mode == TuiThemeMode::Dark) return TuiThemeKind::Dark;
  if (mode == TuiThemeMode::Light) return TuiThemeKind::Light;
  return Term_PrefersLightTheme() ? TuiThemeKind::Light : TuiThemeKind::Dark;
}

TuiTheme TuiTheme_Make(TuiThemeKind kind, bool color) {
  TuiTheme th = {};
  th.Kind = kind;
  th.Color = color;
  if (kind == TuiThemeKind::Light) {
    th.Fg = Color_Rgb(31, 35, 40);
    th.FgStrong = Color_Rgb(13, 17, 23);
    th.FgSoft = Color_Rgb(66, 74, 83);
    th.Muted = Color_Rgb(101, 109, 118);
    th.Faint = Color_Rgb(140, 149, 159);
    th.Rule = Color_Rgb(208, 215, 222);
    th.Accent = Color_Rgb(9, 105, 218);
    th.Ok = Color_Rgb(26, 127, 55);
    th.Warn = Color_Rgb(154, 103, 0);
    th.Err = Color_Rgb(207, 34, 46);
    th.DiffAdd = Color_Rgb(26, 127, 55);
    th.DiffDel = Color_Rgb(207, 34, 46);
    th.SelectBg = Color_Rgb(221, 244, 255);
    th.HoverBg = Color_Rgb(234, 238, 242);
    th.SurfaceBg = Color_Rgb(246, 248, 250);
    th.Code = Color_Rgb(92, 78, 62);
    th.CodeBlock = Color_Rgb(45, 51, 59);
    th.CodeBar = Color_Rgb(190, 198, 206);
    th.Heading = Color_Rgb(13, 17, 23);
    th.Link = Color_Rgb(58, 96, 136);
    th.LinkUrl = Color_Rgb(110, 119, 129);
    th.Quote = Color_Rgb(92, 100, 110);
    th.SyntaxKeyword = Color_Rgb(98, 86, 124);
    th.SyntaxString = Color_Rgb(58, 104, 72);
    th.SyntaxComment = Color_Rgb(118, 126, 136);
    th.SyntaxNumber = Color_Rgb(126, 94, 58);
    th.SyntaxType = Color_Rgb(58, 92, 118);
    th.SyntaxKey = Color_Rgb(48, 56, 66);
    th.ScrollThumb = Color_Rgb(140, 149, 159);
    th.ContextFill = Color_Rgb(110, 119, 129);
  } else {
    th.Fg = Color_Rgb(230, 237, 243);
    th.FgStrong = Color_Rgb(248, 250, 252);
    th.FgSoft = Color_Rgb(189, 198, 209);
    th.Muted = Color_Rgb(125, 133, 144);
    th.Faint = Color_Rgb(94, 102, 114);
    th.Rule = Color_Rgb(54, 61, 72);
    th.Accent = Color_Rgb(125, 211, 252);
    th.Ok = Color_Rgb(134, 239, 172);
    th.Warn = Color_Rgb(253, 224, 71);
    th.Err = Color_Rgb(252, 165, 165);
    th.DiffAdd = Color_Rgb(134, 239, 172);
    th.DiffDel = Color_Rgb(252, 165, 165);
    th.SelectBg = Color_Rgb(30, 48, 72);
    th.HoverBg = Color_Rgb(33, 38, 45);
    th.SurfaceBg = Color_Rgb(22, 27, 34);
    th.Code = Color_Rgb(214, 206, 192);
    th.CodeBlock = Color_Rgb(203, 213, 225);
    th.CodeBar = Color_Rgb(68, 76, 86);
    th.Heading = Color_Rgb(248, 250, 252);
    th.Link = Color_Rgb(168, 198, 224);
    th.LinkUrl = Color_Rgb(110, 118, 129);
    th.Quote = Color_Rgb(156, 163, 175);
    th.SyntaxKeyword = Color_Rgb(192, 184, 208);
    th.SyntaxString = Color_Rgb(167, 196, 174);
    th.SyntaxComment = Color_Rgb(110, 118, 129);
    th.SyntaxNumber = Color_Rgb(209, 188, 162);
    th.SyntaxType = Color_Rgb(176, 198, 214);
    th.SyntaxKey = Color_Rgb(208, 214, 222);
    th.ScrollThumb = Color_Rgb(110, 118, 129);
    th.ContextFill = Color_Rgb(125, 133, 144);
  }
  return th;
}
