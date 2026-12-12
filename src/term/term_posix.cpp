#include "term/term.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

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

bool Term_CopySystemClipboard(StrView data) {
#if defined(__APPLE__)
  if (data.Length == 0) return false;
  if (getenv("SSH_CONNECTION") || getenv("SSH_TTY")) return false;
  int pipefd[2];
  if (pipe(pipefd) != 0) return false;
  fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
  fcntl(pipefd[1], F_SETFD, FD_CLOEXEC);
#if defined(F_SETNOSIGPIPE)
  fcntl(pipefd[1], F_SETNOSIGPIPE, 1);
#endif
  pid_t pid = fork();
  if (pid == 0) {
    close(pipefd[1]);
    if (pipefd[0] != STDIN_FILENO) {
      dup2(pipefd[0], STDIN_FILENO);
      close(pipefd[0]);
    }
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) {
      dup2(nul, STDOUT_FILENO);
      dup2(nul, STDERR_FILENO);
      if (nul > STDERR_FILENO) close(nul);
    } else {
      close(STDOUT_FILENO);
      close(STDERR_FILENO);
    }
    execl("/usr/bin/pbcopy", "pbcopy", (char*)nullptr);
    _exit(127);
  }
  close(pipefd[0]);
  if (pid < 0) {
    close(pipefd[1]);
    return false;
  }
  u32 written = 0;
  while (written < data.Length) {
    ssize_t n = write(pipefd[1], data.Data + written, data.Length - written);
    if (n > 0) {
      written += (u32)n;
    } else if (n < 0 && errno == EINTR) {
      continue;
    } else {
      break;
    }
  }
  close(pipefd[1]);
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) return false;
  }
  return written == data.Length && WIFEXITED(status) &&
         WEXITSTATUS(status) == 0;
#else
  (void)data;
  return false;
#endif
}
