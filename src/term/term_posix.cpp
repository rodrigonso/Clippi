#include "term/term.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

static_assert(sizeof(struct termios) <= sizeof(((Term*)nullptr)->SavedTermios),
              "termios storage too small");
static_assert(alignof(struct termios) <= 8, "termios storage misaligned");

static volatile sig_atomic_t g_sigTermActive = 0;
static int g_sigTermInFd = STDIN_FILENO;
static int g_sigTermOutFd = STDOUT_FILENO;
static struct termios g_sigTermSaved;
static struct sigaction g_prevSigTerm;
static struct sigaction g_prevSigHup;

static void HandleTermSignal(int sig) {
  if (g_sigTermActive) {
    g_sigTermActive = 0;
    const char* teardown = Term_TeardownSequence();
    usize len = 0;
    while (teardown[len]) len++;
    if (write(g_sigTermOutFd, teardown, len) < 0) {}
    (void)tcsetattr(g_sigTermInFd, TCSAFLUSH, &g_sigTermSaved);
  }
  raise(sig);
}

bool Term_IsInteractive() { return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO); }

bool Term_SystemAccent(u8* r, u8* g, u8* b) {
#if defined(__APPLE__)
  // macOS stores a named accent (-1 graphite ... 6 pink), not a colour; an absent key is Multicolor (blue).
  static const u8 ACCENTS[8][3] = {
      {0x98, 0x98, 0x9d}, {0xff, 0x45, 0x3a}, {0xff, 0x9f, 0x0a}, {0xff, 0xd6, 0x0a},
      {0x32, 0xd7, 0x4b}, {0x0a, 0x84, 0xff}, {0xbf, 0x5a, 0xf2}, {0xff, 0x37, 0x5f},
  };
  long accent = 4;
  CFPropertyListRef value =
      CFPreferencesCopyAppValue(CFSTR("AppleAccentColor"), kCFPreferencesAnyApplication);
  if (value) {
    if (CFGetTypeID(value) == CFNumberGetTypeID())
      CFNumberGetValue((CFNumberRef)value, kCFNumberLongType, &accent);
    else if (CFGetTypeID(value) == CFStringGetTypeID())
      accent = CFStringGetIntValue((CFStringRef)value);
    CFRelease(value);
  }
  if (accent < -1 || accent > 6) accent = 4;
  const u8* rgb = ACCENTS[accent + 1];
  *r = rgb[0];
  *g = rgb[1];
  *b = rgb[2];
  return true;
#else
  (void)r;
  (void)g;
  (void)b;
  return false;
#endif
}

bool Term_Enter(Term* t) {
  memset(t, 0, sizeof(*t));
  t->WakeReadFd = -1;
  t->WakeWriteFd = -1;
  if (!Term_IsInteractive()) return false;

  t->InFd = STDIN_FILENO;
  t->OutFd = STDOUT_FILENO;

  int wake[2];
  if (pipe(wake) != 0) return false;
  t->WakeReadFd = wake[0];
  t->WakeWriteFd = wake[1];
  fcntl(t->WakeReadFd, F_SETFL, fcntl(t->WakeReadFd, F_GETFL, 0) | O_NONBLOCK);
  fcntl(t->WakeWriteFd, F_SETFL, fcntl(t->WakeWriteFd, F_GETFL, 0) | O_NONBLOCK);
  // Every shell the agent starts would otherwise hold the UI's wake pipe.
  fcntl(t->WakeReadFd, F_SETFD, FD_CLOEXEC);
  fcntl(t->WakeWriteFd, F_SETFD, FD_CLOEXEC);

  struct termios* saved = (struct termios*)t->SavedTermios;
  if (tcgetattr(t->InFd, saved) != 0) {
    close(t->WakeReadFd);
    close(t->WakeWriteFd);
    t->WakeReadFd = -1;
    t->WakeWriteFd = -1;
    return false;
  }

  struct termios raw = *saved;
  raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
  raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL | BRKINT | INPCK | ISTRIP);
  raw.c_oflag &= ~(tcflag_t)(OPOST);
  raw.c_cc[VMIN] = 1;
  raw.c_cc[VTIME] = 0;
  if (tcsetattr(t->InFd, TCSAFLUSH, &raw) != 0) {
    close(t->WakeReadFd);
    close(t->WakeWriteFd);
    t->WakeReadFd = -1;
    t->WakeWriteFd = -1;
    return false;
  }

  g_sigTermInFd = t->InFd;
  g_sigTermOutFd = t->OutFd;
  g_sigTermSaved = *saved;
  g_sigTermActive = 1;
  struct sigaction sa = {};
  sa.sa_handler = HandleTermSignal;
  sa.sa_flags = SA_RESETHAND;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGTERM, &sa, &g_prevSigTerm);
  sigaction(SIGHUP, &sa, &g_prevSigHup);

  t->Active = true;
  Term_TrackForRestore(t);
  Term_WriteStr(Term_SetupSequence());
  return true;
}

void Term_Exit(Term* t) {
  if (!t->Active) return;
  g_sigTermActive = 0;
  sigaction(SIGTERM, &g_prevSigTerm, nullptr);
  sigaction(SIGHUP, &g_prevSigHup, nullptr);
  Term_WriteStr(Term_TeardownSequence());
  tcsetattr(t->InFd, TCSAFLUSH, (struct termios*)t->SavedTermios);
  if (t->WakeReadFd >= 0) close(t->WakeReadFd);
  if (t->WakeWriteFd >= 0) close(t->WakeWriteFd);
  t->WakeReadFd = -1;
  t->WakeWriteFd = -1;
  t->Active = false;
}

void Term_Size(const Term* t, u16* cols, u16* rows) {
  struct winsize ws;
  if (ioctl(t->OutFd, TIOCGWINSZ, &ws) == 0 && ws.ws_col != 0) {
    *cols = ws.ws_col;
    *rows = ws.ws_row;
  } else {
    *cols = 80;
    *rows = 24;
  }
}

u32 Term_ReadInput(const Term* t, char* buf, u32 cap) {
  ssize_t n = read(t->InFd, buf, cap);
  if (n <= 0) return 0;
  return (u32)n;
}

bool Term_WaitInput(const Term* t, u32 timeoutMs) {
  struct pollfd fds[2] = {};
  fds[0].fd = t->InFd;
  fds[0].events = POLLIN;
  fds[1].fd = t->WakeReadFd;
  fds[1].events = POLLIN;
  int timeout = timeoutMs > 0x7fffffffu ? 0x7fffffff : (int)timeoutMs;
  int result = poll(fds, 2, timeout);
  if (result <= 0) return false;
  if ((fds[1].revents & POLLIN) != 0) {
    char wake[16];
    while (read(t->WakeReadFd, wake, sizeof(wake)) > 0) {}
    return false;
  }
  return (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0;
}

void Term_WakeInput(const Term* t) {
  if (!t->Active || t->WakeWriteFd < 0) return;
  char wake = 1;
  if (write(t->WakeWriteFd, &wake, 1) < 0) {}
}
