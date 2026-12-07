#pragma once
#include "base/arena.h"
#include "base/str.h"

#define OPENAI_CODEX_OAUTH_CLIENT_ID "app_EMoamEEZ73f0CkXaXp7hrann"
#define OPENAI_CODEX_OAUTH_TOKEN_URL "https://auth.openai.com/oauth/token"
#define OPENAI_CODEX_OAUTH_DEVICE_USERCODE_URL "https://auth.openai.com/api/accounts/deviceauth/usercode"
#define OPENAI_CODEX_OAUTH_DEVICE_TOKEN_URL "https://auth.openai.com/api/accounts/deviceauth/token"
#define OPENAI_CODEX_OAUTH_DEVICE_VERIFY_URL "https://auth.openai.com/codex/device"
#define OPENAI_CODEX_OAUTH_DEVICE_REDIRECT_URI "https://auth.openai.com/deviceauth/callback"

StrView OpenAICodexOAuth_RefreshBody(Arena* arena, StrView refreshToken);

struct OpenAICodexTokens {
  bool Ok;
  StrView Access;
  StrView Refresh;
  StrView AccountId;
  u64 ExpiresAtMs;
  StrView Error;
};

OpenAICodexTokens OpenAICodexOAuth_ParseTokens(Arena* arena, i32 status, StrView body,
                                               StrView transportError,
                                               StrView previousRefresh, u64 nowMs);

StrView OpenAICodexOAuth_AccountId(Arena* arena, StrView accessToken);
u64 OpenAICodexOAuth_TokenExpiry(Arena* arena, StrView accessToken);

OpenAICodexTokens OpenAICodexOAuth_Refresh(Arena* arena, StrView refreshToken,
                                           volatile i32* abort);

struct OpenAICodexDeviceCode {
  bool Ok;
  StrView DeviceAuthId;
  StrView UserCode;
  StrView VerificationUrl;
  u32 IntervalSeconds;
  StrView Error;
};

enum class OpenAICodexDevicePollStatus : u8 {
  Pending,
  Ready,
  Failed,
};

struct OpenAICodexDevicePoll {
  OpenAICodexDevicePollStatus Status;
  StrView AuthorizationCode;
  StrView CodeVerifier;
  StrView Error;
};

OpenAICodexDeviceCode OpenAICodexOAuth_ParseDeviceCode(Arena* arena, i32 status,
                                                       StrView body,
                                                       StrView transportError);
OpenAICodexDevicePoll OpenAICodexOAuth_ParseDevicePoll(Arena* arena, i32 status,
                                                       StrView body,
                                                       StrView transportError);
OpenAICodexDeviceCode OpenAICodexOAuth_StartDeviceCode(Arena* arena,
                                                       volatile i32* abort);
OpenAICodexDevicePoll OpenAICodexOAuth_PollDeviceCode(Arena* arena,
                                                      StrView deviceAuthId,
                                                      StrView userCode,
                                                      volatile i32* abort);
OpenAICodexTokens OpenAICodexOAuth_ExchangeDevice(Arena* arena, StrView code,
                                                  StrView verifier,
                                                  volatile i32* abort);
