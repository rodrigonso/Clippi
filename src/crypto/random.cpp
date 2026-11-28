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

#else
#include <stdlib.h>

void RandomBytes(byte* out, u32 len) {
  if (!len) return;
  arc4random_buf(out, len);
}
#endif
