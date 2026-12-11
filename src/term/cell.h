#pragma once
#include "base/basics.h"
#include "base/str.h"

enum : u8 {
  ATTR_NONE = 0,
  ATTR_BOLD = 1 << 0,
  ATTR_DIM = 1 << 1,
  ATTR_ITALIC = 1 << 2,
  ATTR_UNDERLINE = 1 << 3,
  ATTR_REVERSE = 1 << 4,
  ATTR_STRIKE = 1 << 5,
};

enum class ColorKind : u8 {
  Default = 0,
  Indexed = 1,
  Rgb = 2,
};

struct Color {
  u32 Raw;
};

constexpr Color COL_DEFAULT = {0};

inline constexpr Color Color_Index(u8 index) {
  return Color{((u32)ColorKind::Indexed << 24) | index};
}

inline constexpr Color Color_Rgb(u8 r, u8 g, u8 b) {
  return Color{((u32)ColorKind::Rgb << 24) | ((u32)r << 16) | ((u32)g << 8) | b};
}

inline constexpr ColorKind Color_Kind(Color c) { return (ColorKind)(c.Raw >> 24); }
inline constexpr bool Color_IsDefault(Color c) { return Color_Kind(c) == ColorKind::Default; }
inline constexpr u8 Color_Idx(Color c) { return (u8)(c.Raw & 0xffu); }
inline constexpr u8 Color_R(Color c) { return (u8)((c.Raw >> 16) & 0xffu); }
inline constexpr u8 Color_G(Color c) { return (u8)((c.Raw >> 8) & 0xffu); }
inline constexpr u8 Color_B(Color c) { return (u8)(c.Raw & 0xffu); }
inline constexpr bool operator==(Color a, Color b) { return a.Raw == b.Raw; }
inline constexpr bool operator!=(Color a, Color b) { return a.Raw != b.Raw; }

struct Style {
  Color Fg;
  Color Bg;
  u8 Attr;
};

inline constexpr Style StyleMake(Color fg, Color bg, u8 attr) { return Style{fg, bg, attr}; }
inline constexpr Style StyleDefault() { return Style{COL_DEFAULT, COL_DEFAULT, ATTR_NONE}; }
inline constexpr bool StyleEq(Style a, Style b) {
  return a.Fg == b.Fg && a.Bg == b.Bg && a.Attr == b.Attr;
}

u8 Color_NearestXterm256(u8 r, u8 g, u8 b);
u8 Color_ToXterm256(Color c);

const u32 CELL_CONT = 0xFFFFFFFFu;

struct Cell {
  u32 Ch;
  Style St;
};

inline bool CellEq(Cell a, Cell b) { return a.Ch == b.Ch && StyleEq(a.St, b.St); }

u32 CharWidth(u32 cp);

inline u32 CharCellWidth(u32 cp) {
  u32 width = CharWidth(cp);
  return width < 1 ? 1 : width;
}

inline bool Utf8IsContinuation(char c) { return ((u8)c & 0xC0) == 0x80; }

u32 Utf8Decode(StrView s, u32* i);

inline bool Utf8IsControl(u32 cp) { return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F); }

u32 TextWidth(StrView s);
u32 TextCellWidth(StrView s);
