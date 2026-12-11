#include "term/term.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/str.h"
#include "crypto/base64.h"

static Term* g_active = nullptr;
static bool g_atexitArmed = false;

void Term_Write(const char* data, u32 len) {
  u32 written = 0;
  while (written < len) {
    size_t n = fwrite(data + written, 1, len - written, stdout);
    if (n == 0) break;
    written += (u32)n;
  }
  fflush(stdout);
}

void Term_WriteStr(const char* s) { Term_Write(s, (u32)strlen(s)); }

static const char kSetup[] =
    "\x1b[?1049h\x1b[2J\x1b[H\x1b[?2004h\x1b[?1003h\x1b[?1006h"
    "\x1b[>4;2m\x1b[>1u";

static const char kTeardown[] =
    "\x1b[<1u\x1b[>4;0m"
    "\x1b[?1006l\x1b[?1003l\x1b[?2004l\x1b[?25h\x1b[?1049l";

const char* Term_SetupSequence() { return kSetup; }
const char* Term_TeardownSequence() { return kTeardown; }

static bool EnvContainsInsensitive(const char* name, StrView needle) {
  const char* value = getenv(name);
  if (!value || !value[0]) return false;
  return StrView_ContainsInsensitiveAscii(SV(value), needle);
}

bool Term_SupportsTrueColor() {
  const char* colorterm = getenv("COLORTERM");
  if (colorterm && colorterm[0]) {
    StrView v = SV(colorterm);
    if (StrView_ContainsInsensitiveAscii(v, SVL("truecolor")) ||
        StrView_ContainsInsensitiveAscii(v, SVL("24bit")))
      return true;
  }
  const char* termProgram = getenv("TERM_PROGRAM");
  if (termProgram && termProgram[0]) {
    StrView p = SV(termProgram);
    if (StrView_ContainsInsensitiveAscii(p, SVL("Apple_Terminal"))) return false;
    if (StrView_ContainsInsensitiveAscii(p, SVL("iTerm")) ||
        StrView_ContainsInsensitiveAscii(p, SVL("WezTerm")) ||
        StrView_ContainsInsensitiveAscii(p, SVL("ghostty")) ||
        StrView_ContainsInsensitiveAscii(p, SVL("vscode")) ||
        StrView_ContainsInsensitiveAscii(p, SVL("Hyper")) ||
        StrView_ContainsInsensitiveAscii(p, SVL("Tabby")))
      return true;
  }
  if (getenv("WT_SESSION") || getenv("KITTY_WINDOW_ID") || getenv("GHOSTTY_RESOURCES_DIR"))
    return true;
  if (EnvContainsInsensitive("TERM", SVL("direct")) ||
      EnvContainsInsensitive("TERM", SVL("kitty")) ||
      EnvContainsInsensitive("TERM", SVL("alacritty")) ||
      EnvContainsInsensitive("TERM", SVL("ghostty")) ||
      EnvContainsInsensitive("TERM", SVL("wezterm")))
    return true;
#if defined(_WIN32)
  return true;
#else
  return false;
#endif
}

bool Term_PrefersLightTheme() {
  const char* forced = getenv("CLIPPI_THEME");
  if (forced && forced[0]) {
    StrView v = SV(forced);
    if (StrView_ContainsInsensitiveAscii(v, SVL("light"))) return true;
    if (StrView_ContainsInsensitiveAscii(v, SVL("dark"))) return false;
  }
  const char* colorfgbg = getenv("COLORFGBG");
  if (colorfgbg && colorfgbg[0]) {
    const char* semi = strrchr(colorfgbg, ';');
    if (semi && semi[1] >= '0' && semi[1] <= '9') {
      u32 bg = (u32)strtoul(semi + 1, nullptr, 10);
      return bg == 7 || bg == 15;
    }
  }
  return false;
}

void Term_AppendOSC52(StrBuf* out, StrView data) {
  u32 encodedLen = ((data.Length + 2) / 3) * 4;
  StrBuf_Ensure(out, 8 + encodedLen);
  usize mark = out->Backing->Used;
  StrView encoded = Base64Encode(out->Backing, (const byte*)data.Data, data.Length);
  StrBuf_Append(out, SVL("\x1b]52;c;"));
  StrBuf_Append(out, encoded);
  StrBuf_AppendChar(out, '\x07');
  ArenaRestore(out->Backing, mark);
}

static void RestoreAtExit() {
  if (g_active && g_active->Active) Term_Exit(g_active);
}

void Term_TrackForRestore(Term* t) {
  g_active = t;
  if (!g_atexitArmed) {
    atexit(RestoreAtExit);
    g_atexitArmed = true;
  }
}
