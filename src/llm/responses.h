#pragma once
#include "base/arena.h"
#include "base/array.h"
#include "base/str.h"
#include "llm/model_list.h"
#include "llm/types.h"
#include "net/http.h"

enum class ResponsesDialect : u8 { OpenRouter, OpenAI, ChatGptCodex };

struct ResponsesEndpoint {
  StrView Id;
  StrView BaseUrl;
  const char* BaseUrlEnvVar;
  ResponsesDialect Dialect;
};

#define RESPONSES_CODEX_CLIENT_VERSION "0.169.0"

constexpr u32 RESPONSES_HEADER_CAPACITY = 8;

StrView Responses_NormalizeCacheKey(StrView key);

bool Responses_BuildHeaders(Arena* arena, ProviderAuth auth,
                            ResponsesDialect dialect, bool streaming,
                            StrView promptCacheKey, HttpHeader* headers,
                            u32* count, StrView* error);

StrView ResponsesEndpoint_ResolveBaseUrl(Arena* arena,
                                         const ResponsesEndpoint* endpoint);

StrView Responses_Url(Arena* arena, StrView baseUrl, const char* path);

StrView Responses_CodexUrl(Arena* arena, StrView baseUrl, const char* path);

StrBuf Responses_BuildRequest(
    Arena* arena, const Model* model, const LlmContext* context,
    const StreamOptions* options,
    ResponsesDialect dialect = ResponsesDialect::OpenRouter);

struct ResponsesSlot {
  i64 OutputIndex;
  u32 ContentIndex;
  u8 Kind;
  StrBuf Value;
  StrView ItemId;
  StrView CallId;
  StrView Name;
  StrView Phase;
  StrView Signature;
  bool Finished;
};

struct ResponsesParse {
  Arena* Mem;
  Arena EventMem;
  StrBuf Buffer;
  StrBuf EventData;
  Message* Msg;
  StreamSink Sink;
  Array<ResponsesSlot> Slots;
  Usage Use;
  StopReason Stop;
  StrView Error;
  bool SawTool;
  bool SawTerminal;
  bool SawError;
  bool Finished;
};

void ResponsesParse_Init(ResponsesParse* state, Arena* arena, Message* message,
                         StreamSink sink);
void ResponsesParse_Feed(ResponsesParse* state, StrView chunk);
void ResponsesParse_Finish(ResponsesParse* state);

inline bool ResponsesParse_SawTerminal(const ResponsesParse* state) {
  return state && state->SawTerminal;
}

Model Responses_Model(Arena* arena, const ResponsesEndpoint* endpoint,
                      StrView modelId);

bool Responses_ParseModelsResponse(Arena* arena,
                                   const ResponsesEndpoint* endpoint,
                                   StrView response, ProviderModelList* out);

bool Responses_ParseCodexModelsResponse(Arena* arena,
                                        const ResponsesEndpoint* endpoint,
                                        StrView response,
                                        ProviderModelList* out);

typedef HttpResponse (*ResponsesModelsFetchFn)(void* user, Arena* arena,
                                               const HttpRequest* request,
                                               volatile i32* abort);

Provider Responses_Provider();
ProviderModelList Responses_ListModels(Arena* arena,
                                       const ResponsesEndpoint* endpoint,
                                       ProviderAuth auth, volatile i32* abort);
ProviderModelList Responses_ListModelsWithFetch(
    Arena* arena, const ResponsesEndpoint* endpoint, ProviderAuth auth,
    volatile i32* abort, ResponsesModelsFetchFn fetch, void* fetchUser);
