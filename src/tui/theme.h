#pragma once
#include "base/str.h"
#include "term/cell.h"

enum class TuiThemeMode : u8 {
  Auto = 0,
  Dark = 1,
  Light = 2,
};

enum class TuiThemeKind : u8 {
  Dark = 0,
  Light = 1,
};

struct TuiTheme {
  TuiThemeKind Kind;
  bool Color;
  ::Color Fg;
  ::Color FgStrong;
  ::Color FgSoft;
  ::Color Muted;
  ::Color Faint;
  ::Color Rule;
  ::Color Accent;
  ::Color Ok;
  ::Color Warn;
  ::Color Err;
  ::Color DiffAdd;
  ::Color DiffDel;
  ::Color SelectBg;
  ::Color HoverBg;
  ::Color SurfaceBg;
  ::Color Code;
  ::Color CodeBlock;
  ::Color CodeBar;
  ::Color Heading;
  ::Color Link;
  ::Color LinkUrl;
  ::Color Quote;
  ::Color SyntaxKeyword;
  ::Color SyntaxString;
  ::Color SyntaxComment;
  ::Color SyntaxNumber;
  ::Color SyntaxType;
  ::Color SyntaxKey;
  ::Color ScrollThumb;
  ::Color ContextFill;
};

StrView TuiThemeMode_Name(TuiThemeMode mode);
bool TuiThemeMode_Parse(StrView text, TuiThemeMode* out);
TuiThemeKind TuiTheme_Resolve(TuiThemeMode mode);
TuiTheme TuiTheme_Make(TuiThemeKind kind, bool color);

inline Color TuiTheme_Color(const TuiTheme& th, Color c) {
  return th.Color ? c : COL_DEFAULT;
}

inline Style TuiTheme_Fg(const TuiTheme& th, Color fg, u8 attr = ATTR_NONE) {
  return StyleMake(TuiTheme_Color(th, fg), COL_DEFAULT, attr);
}

inline Style TuiTheme_Style(const TuiTheme& th, Color fg, Color bg, u8 attr = ATTR_NONE) {
  return StyleMake(TuiTheme_Color(th, fg), TuiTheme_Color(th, bg), attr);
}
