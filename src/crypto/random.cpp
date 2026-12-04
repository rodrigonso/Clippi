#include "crypto/random.h"

#if defined(_WIN32)
#include <windows.h>
// bcrypt.h must follow windows.h
#include <bcrypt.h>

void RandomBytes(byte* out, u32 len) {
  if (!len) return;
  NTSTATUS status =
      BCryptGenRandom(nullptr, out, len, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  FFI(!BCRYPT_SUCCESS(status));
}

#elif defined(__APPLE__)
#include <stdlib.h>

void RandomBytes(byte* out, u32 len) {
  if (!len) return;
  arc4random_buf(out, len);
}
#else
#include <errno.h>
#include <sys/random.h>

void RandomBytes(byte* out, u32 len) {
  u32 offset = 0;
  while (offset < len) {
    ssize_t n = getrandom(out + offset, len - offset, 0);
    if (n < 0) {
      if (errno == EINTR) continue;
      FFI(true);
    }
    FFI(n == 0);
    offset += (u32)n;
  }
}
#endif
