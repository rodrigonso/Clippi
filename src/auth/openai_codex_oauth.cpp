#include "auth/openai_codex_oauth.h"

#include "crypto/base64.h"
#include "json/json.h"
#include "net/http.h"

namespace {

bool IsUnreserved(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '-' || c == '.' || c == '_' || c == '~';
}

void AppendFormField(StrBuf* body, const char* name, StrView value) {
  static const char* hex = "0123456789ABCDEF";
  if (body->Length) StrBuf_AppendChar(body, '&');
  StrBuf_AppendCStr(body, name);
  StrBuf_AppendChar(body, '=');
  for (u32 i = 0; i < value.Length; i++) {
    char c = value.Data[i];
    if (IsUnreserved(c)) {
      StrBuf_AppendChar(body, c);
    } else {
      StrBuf_AppendChar(body, '%');
      StrBuf_AppendChar(body, hex[((u8)c >> 4) & 15]);
      StrBuf_AppendChar(body, hex[(u8)c & 15]);
    }
  }
}

u32 FindChar(StrView s, char c) {
  for (u32 i = 0; i < s.Length; i++)
    if (s.Data[i] == c) return i;
  return s.Length;
}

JsonValue* AccessTokenClaims(Arena* arena, StrView token) {
  u32 first = FindChar(token, '.');
  if (first == token.Length) return nullptr;
  StrView rest = {token.Data + first + 1, token.Length - first - 1};
  u32 second = FindChar(rest, '.');
  if (second == rest.Length) return nullptr;
  StrView payload = {};
  if (!Base64UrlDecode(arena, StrView{rest.Data, second}, &payload)) return nullptr;
  JsonValue* claims = Json_Parse(arena, payload);
  return Json_IsObject(claims) ? claims : nullptr;
}

StrView TokenErrorDetail(JsonValue* root) {
  JsonValue* error = Json_Get(root, "error");
  StrView detail = Json_IsObject(error) ? Json_GetStr(error, "message") : StrView{};
  if (!detail.Length) detail = Json_GetStr(root, "error_description");
  if (!detail.Length && Json_IsObject(error)) detail = Json_GetStr(error, "code");
  if (!detail.Length && Json_IsString(error)) detail = error->Str;
  return detail;
}

OpenAICodexTokens Failure(StrView error) {
  OpenAICodexTokens result = {};
  result.Error = error;
  return result;
}

OpenAICodexTokens PostTokenForm(Arena* arena, StrView body, StrView previousRefresh,
                                volatile i32* abort) {
  HttpHeader headers[] = {
      {SVL("content-type"), SVL("application/x-www-form-urlencoded")},
      {SVL("accept"), SVL("application/json")},
  };
  HttpRequest request = {};
  request.Method = SVL("POST");
  request.Url = SVL(OPENAI_CODEX_OAUTH_TOKEN_URL);
  request.Headers = headers;
  request.HeaderCount = (u32)(sizeof(headers) / sizeof(headers[0]));
  request.Body = body;
  request.TimeoutMs = 60 * 1000;
  request.MaxResponseBytes = 1u << 20;
  HttpResponse response = Http_Fetch(arena, &request, abort);
  return OpenAICodexOAuth_ParseTokens(arena, response.Status, response.Body,
                                      response.Error, previousRefresh, NowMillis());
}

}

StrView OpenAICodexOAuth_RefreshBody(Arena* arena, StrView refreshToken) {
  StrBuf body = StrBuf_Make(arena, 96 + refreshToken.Length * 3);
  AppendFormField(&body, "grant_type", SVL("refresh_token"));
  AppendFormField(&body, "refresh_token", refreshToken);
  AppendFormField(&body, "client_id", SVL(OPENAI_CODEX_OAUTH_CLIENT_ID));
  return StrBuf_View(&body);
}

StrView OpenAICodexOAuth_AccountId(Arena* arena, StrView accessToken) {
  JsonValue* claims = AccessTokenClaims(arena, accessToken);
  JsonValue* auth = Json_Get(claims, "https://api.openai.com/auth");
  return Json_GetStr(auth, "chatgpt_account_id");
}

u64 OpenAICodexOAuth_TokenExpiry(Arena* arena, StrView accessToken) {
  JsonValue* claims = AccessTokenClaims(arena, accessToken);
  f64 exp = Json_GetNum(claims, "exp", 0);
  return exp > 0 && exp < 9.0e12 ? (u64)exp * 1000 : 0;
}

OpenAICodexTokens OpenAICodexOAuth_ParseTokens(Arena* arena, i32 status, StrView body,
                                               StrView transportError,
                                               StrView previousRefresh, u64 nowMs) {
  if (status < 0)
    return Failure(transportError.Length ? transportError : SVL("the request failed"));
  JsonValue* root = Json_ParseCopy(arena, body);
  if (status < 200 || status >= 300) {
    StrView detail = TokenErrorDetail(root);
    StrBuf message = StrBuf_Make(arena, detail.Length + 32);
    StrBuf_AppendCStr(&message, "HTTP ");
    StrBuf_AppendI64(&message, status);
    if (detail.Length) {
      StrBuf_AppendCStr(&message, ": ");
      StrBuf_Append(&message, detail);
    }
    return Failure(StrBuf_View(&message));
  }

  StrView access = Json_GetStr(root, "access_token");
  if (!access.Length) return Failure(SVL("the response did not contain an access token"));
  StrView refresh = Json_GetStr(root, "refresh_token");
  if (!refresh.Length) refresh = previousRefresh;
  if (!refresh.Length) return Failure(SVL("the response did not contain a refresh token"));
  StrView accountId = OpenAICodexOAuth_AccountId(arena, access);
  if (!accountId.Length)
    return Failure(SVL("the access token does not identify a ChatGPT account"));

  f64 expiresIn = Json_GetNum(root, "expires_in", 0);
  u64 expiresAt = expiresIn > 0 && expiresIn < 9.0e9
                      ? nowMs + (u64)expiresIn * 1000
                      : OpenAICodexOAuth_TokenExpiry(arena, access);
  if (!expiresAt) return Failure(SVL("the response did not say when the token expires"));

  OpenAICodexTokens result = {};
  result.Ok = true;
  result.Access = access;
  result.Refresh = StrView_Dup(arena, refresh);
  result.AccountId = accountId;
  result.ExpiresAtMs = expiresAt;
  return result;
}

OpenAICodexTokens OpenAICodexOAuth_Refresh(Arena* arena, StrView refreshToken,
                                           volatile i32* abort) {
  return PostTokenForm(arena, OpenAICodexOAuth_RefreshBody(arena, refreshToken),
                       refreshToken, abort);
}

OpenAICodexDeviceCode OpenAICodexOAuth_ParseDeviceCode(Arena* arena, i32 status,
                                                       StrView body,
                                                       StrView transportError) {
  OpenAICodexDeviceCode result = {};
  if (status < 0) {
    result.Error = transportError.Length ? transportError : SVL("the request failed");
    return result;
  }
  JsonValue* root = Json_ParseCopy(arena, body);
  if (status < 200 || status >= 300) {
    StrView detail = TokenErrorDetail(root);
    StrBuf msg = StrBuf_Make(arena, detail.Length + 32);
    StrBuf_AppendCStr(&msg, "HTTP ");
    StrBuf_AppendI64(&msg, status);
    if (detail.Length) {
      StrBuf_AppendCStr(&msg, ": ");
      StrBuf_Append(&msg, detail);
    }
    result.Error = StrBuf_View(&msg);
    return result;
  }
  StrView deviceAuthId = Json_GetStr(root, "device_auth_id");
  StrView userCode = Json_GetStr(root, "user_code");
  if (!deviceAuthId.Length || !userCode.Length) {
    result.Error = SVL("device authorization response was incomplete");
    return result;
  }
  i64 interval = 5;
  JsonValue* intervalVal = Json_Get(root, "interval");
  if (intervalVal) {
    if (intervalVal->Kind == JsonKind::Number) {
      interval = (i64)intervalVal->Number;
    } else if (intervalVal->Kind == JsonKind::String && intervalVal->Str.Length) {
      i64 parsed = 0;
      bool valid = true;
      for (u32 i = 0; i < intervalVal->Str.Length; i++) {
        char c = intervalVal->Str.Data[i];
        if (c < '0' || c > '9') {
          valid = false;
          break;
        }
        parsed = parsed * 10 + (c - '0');
        if (parsed > 3600) break;
      }
      if (valid && parsed > 0) interval = parsed;
    }
  }
  if (interval < 1) interval = 5;
  if (interval > 60) interval = 60;
  result.Ok = true;
  result.DeviceAuthId = StrView_Dup(arena, deviceAuthId);
  result.UserCode = StrView_Dup(arena, userCode);
  result.VerificationUrl = SVL(OPENAI_CODEX_OAUTH_DEVICE_VERIFY_URL);
  result.IntervalSeconds = (u32)interval;
  return result;
}

OpenAICodexDevicePoll OpenAICodexOAuth_ParseDevicePoll(Arena* arena, i32 status,
                                                       StrView body,
                                                       StrView transportError) {
  OpenAICodexDevicePoll result = {};
  result.Status = OpenAICodexDevicePollStatus::Failed;
  if (status < 0) {
    result.Error = transportError.Length ? transportError : SVL("the request failed");
    return result;
  }
  if (status == 403 || status == 404) {
    result.Status = OpenAICodexDevicePollStatus::Pending;
    return result;
  }
  JsonValue* root = Json_ParseCopy(arena, body);
  if (status < 200 || status >= 300) {
    StrView detail = TokenErrorDetail(root);
    if (StrView_EqCStr(detail, "authorization_pending") ||
        StrView_EqCStr(detail, "slow_down")) {
      result.Status = OpenAICodexDevicePollStatus::Pending;
      return result;
    }
    StrBuf msg = StrBuf_Make(arena, detail.Length + 32);
    StrBuf_AppendCStr(&msg, "HTTP ");
    StrBuf_AppendI64(&msg, status);
    if (detail.Length) {
      StrBuf_AppendCStr(&msg, ": ");
      StrBuf_Append(&msg, detail);
    }
    result.Error = StrBuf_View(&msg);
    return result;
  }
  StrView code = Json_GetStr(root, "authorization_code");
  StrView verifier = Json_GetStr(root, "code_verifier");
  if (!code.Length || !verifier.Length) {
    result.Error = SVL("device token response was incomplete");
    return result;
  }
  result.Status = OpenAICodexDevicePollStatus::Ready;
  result.AuthorizationCode = StrView_Dup(arena, code);
  result.CodeVerifier = StrView_Dup(arena, verifier);
  return result;
}

OpenAICodexDeviceCode OpenAICodexOAuth_StartDeviceCode(Arena* arena,
                                                       volatile i32* abort) {
  StrBuf body = StrBuf_Make(arena, 96);
  StrBuf_AppendCStr(&body, "{\"client_id\":\"");
  StrBuf_AppendCStr(&body, OPENAI_CODEX_OAUTH_CLIENT_ID);
  StrBuf_AppendCStr(&body, "\"}");
  HttpHeader headers[] = {
      {SVL("content-type"), SVL("application/json")},
      {SVL("accept"), SVL("application/json")},
  };
  HttpRequest req = {};
  req.Method = SVL("POST");
  req.Url = SVL(OPENAI_CODEX_OAUTH_DEVICE_USERCODE_URL);
  req.Headers = headers;
  req.HeaderCount = 2;
  req.Body = StrBuf_View(&body);
  req.TimeoutMs = 30 * 1000;
  req.MaxResponseBytes = 1u << 20;
  HttpResponse resp = Http_Fetch(arena, &req, abort);
  return OpenAICodexOAuth_ParseDeviceCode(arena, resp.Status, resp.Body,
                                          resp.Error);
}

OpenAICodexDevicePoll OpenAICodexOAuth_PollDeviceCode(Arena* arena,
                                                      StrView deviceAuthId,
                                                      StrView userCode,
                                                      volatile i32* abort) {
  StrBuf body = StrBuf_Make(arena, deviceAuthId.Length + userCode.Length + 64);
  StrBuf_AppendCStr(&body, "{\"device_auth_id\":");
  Json_WriteString(&body, deviceAuthId);
  StrBuf_AppendCStr(&body, ",\"user_code\":");
  Json_WriteString(&body, userCode);
  StrBuf_AppendChar(&body, '}');
  HttpHeader headers[] = {
      {SVL("content-type"), SVL("application/json")},
      {SVL("accept"), SVL("application/json")},
  };
  HttpRequest req = {};
  req.Method = SVL("POST");
  req.Url = SVL(OPENAI_CODEX_OAUTH_DEVICE_TOKEN_URL);
  req.Headers = headers;
  req.HeaderCount = 2;
  req.Body = StrBuf_View(&body);
  req.TimeoutMs = 30 * 1000;
  req.MaxResponseBytes = 1u << 20;
  HttpResponse resp = Http_Fetch(arena, &req, abort);
  return OpenAICodexOAuth_ParseDevicePoll(arena, resp.Status, resp.Body,
                                          resp.Error);
}

OpenAICodexTokens OpenAICodexOAuth_ExchangeDevice(Arena* arena, StrView code,
                                                  StrView verifier,
                                                  volatile i32* abort) {
  StrBuf body = StrBuf_Make(arena, 192 + (code.Length + verifier.Length) * 3);
  AppendFormField(&body, "grant_type", SVL("authorization_code"));
  AppendFormField(&body, "client_id", SVL(OPENAI_CODEX_OAUTH_CLIENT_ID));
  AppendFormField(&body, "code", code);
  AppendFormField(&body, "code_verifier", verifier);
  AppendFormField(&body, "redirect_uri",
                  SVL(OPENAI_CODEX_OAUTH_DEVICE_REDIRECT_URI));
  return PostTokenForm(arena, StrBuf_View(&body), StrView{}, abort);
}
