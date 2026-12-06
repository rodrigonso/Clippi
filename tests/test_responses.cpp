#include <string.h>

#include "base/arena.h"
#include "check.h"
#include "llm/responses.h"

namespace {

bool Contains(StrView haystack, const char* needle) {
  return StrView_Contains(haystack, needle);
}

struct EventLog {
  StreamEventKind Kinds[64];
  u32 Indices[64];
  u32 Count;
  StrBuf Text;
  StrBuf Thinking;
  StrBuf Args;
};

void OnEvent(void* user, const StreamEvent& ev) {
  EventLog* log = (EventLog*)user;
  if (log->Count < 64) {
    log->Kinds[log->Count] = ev.Kind;
    log->Indices[log->Count] = ev.ContentIndex;
    log->Count++;
  }
  if (ev.Kind == StreamEventKind::TextDelta) StrBuf_Append(&log->Text, ev.Delta);
  if (ev.Kind == StreamEventKind::ThinkingDelta)
    StrBuf_Append(&log->Thinking, ev.Delta);
  if (ev.Kind == StreamEventKind::ToolCallDelta)
    StrBuf_Append(&log->Args, ev.Delta);
}

u32 CountKind(const EventLog* log, StreamEventKind kind) {
  u32 count = 0;
  for (u32 i = 0; i < log->Count; i++)
    if (log->Kinds[i] == kind) count++;
  return count;
}

EventLog MakeLog(Arena* arena) {
  EventLog log = {};
  log.Text = StrBuf_Make(arena, 256);
  log.Thinking = StrBuf_Make(arena, 256);
  log.Args = StrBuf_Make(arena, 256);
  return log;
}

void FeedByByte(ResponsesParse* state, const char* sse) {
  for (const char* p = sse; *p; p++) ResponsesParse_Feed(state, StrView{p, 1u});
}

Model TestModel() {
  Model model = {};
  model.Id = SVL("test-model");
  model.Name = SVL("Test Model");
  model.Provider = SVL("openrouter");
  model.BaseUrl = SVL("https://openrouter.ai/api/v1");
  model.ContextWindow = 200000;
  model.Reasoning = true;
  model.EffortMask = MODEL_EFFORT_ALL_MASK;
  model.DefaultEffort = ModelEffort::Medium;
  return model;
}

void TestUrls() {
  Arena arena = ArenaCreate();
  CHECK(StrView_EqCStr(
      Responses_Url(&arena, SVL("https://openrouter.ai/api/v1"), "responses"),
      "https://openrouter.ai/api/v1/responses"));
  CHECK(StrView_EqCStr(
      Responses_Url(&arena, SVL("https://gateway.test/api/v1"), "models"),
      "https://gateway.test/api/v1/models"));
  CHECK(StrView_EqCStr(
      Responses_Url(&arena, SVL("http://localhost:8000/v1"), "responses"),
      "http://localhost:8000/v1/responses"));
  CHECK(StrView_EqCStr(
      Responses_CodexUrl(&arena, SVL("https://chatgpt.com/backend-api"), "responses"),
      "https://chatgpt.com/backend-api/codex/responses"));
  CHECK(StrView_EqCStr(
      Responses_CodexUrl(&arena, SVL("http://localhost:9000/codex"), "responses"),
      "http://localhost:9000/codex/responses"));

  ResponsesEndpoint endpoint = {};
  endpoint.BaseUrl = SVL("https://example.test/api/");
  CHECK(StrView_EqCStr(ResponsesEndpoint_ResolveBaseUrl(&arena, &endpoint),
                       "https://example.test/api"));
  CHECK(ResponsesEndpoint_ResolveBaseUrl(&arena, nullptr).Length == 0);
  ArenaRelease(&arena);
}

void TestRequestBasics() {
  Arena arena = ArenaCreate();
  Model model = TestModel();
  Message messages[] = {Message_User(&arena, SVL("hello \"world\""))};
  LlmContext context = {};
  context.SystemPrompt = SVL("be brief");
  context.Messages = messages;
  context.MessageCount = 1;
  StreamOptions options = {};
  options.MaxTokens = 4096;
  options.Profile.Effort = ModelEffort::Low;

  StrBuf request = Responses_BuildRequest(&arena, &model, &context, &options);
  StrView body = StrBuf_View(&request);
  CHECK_ALL(Contains(body, "\"model\":\"test-model\""),
            Contains(body, "\"store\":false"), Contains(body, "\"stream\":true"),
            Contains(body, "\"instructions\":\"be brief\""),
            Contains(body, "\"max_output_tokens\":4096"));
  CHECK_ALL(
      Contains(body, "\"reasoning\":{\"effort\":\"low\",\"summary\":\"auto\"}"),
      Contains(body, "\"include\":[\"reasoning.encrypted_content\"]"));
  CHECK(Contains(body,
                 "{\"type\":\"message\",\"role\":\"user\",\"content\":"
                 "[{\"type\":\"input_text\",\"text\":\"hello \\\"world\\\"\"}]}"));

  options.Profile.Effort = ModelEffort::Ultra;
  StrBuf ultra = Responses_BuildRequest(&arena, &model, &context, &options);
  CHECK(Contains(StrBuf_View(&ultra), "\"reasoning\":{\"effort\":\"max\""));

  options.Profile.Effort = ModelEffort::XHigh;
  StrBuf xhigh = Responses_BuildRequest(&arena, &model, &context, &options);
  CHECK(Contains(StrBuf_View(&xhigh), "\"reasoning\":{\"effort\":\"xhigh\""));

  Model plain = model;
  plain.EffortMask = 0;
  plain.DefaultEffort = ModelEffort::None;
  plain.Reasoning = false;
  StreamOptions none = {};
  StrBuf bareBuf = Responses_BuildRequest(&arena, &plain, &context, &none);
  StrView bare = StrBuf_View(&bareBuf);
  CHECK_ALL(!Contains(bare, "\"reasoning\":{"),
            !Contains(bare, "max_output_tokens"));

  options.Profile.Effort = ModelEffort::Ultra;
  LlmContext unprompted = context;
  unprompted.SystemPrompt = {};
  StrBuf codexBuf = Responses_BuildRequest(&arena, &model, &unprompted, &options,
                                           ResponsesDialect::ChatGptCodex);
  StrView codex = StrBuf_View(&codexBuf);
  CHECK_ALL(!Contains(codex, "max_output_tokens"),
            Contains(codex, "\"instructions\":\"You are a helpful assistant.\""),
            Contains(codex, "\"reasoning\":{\"effort\":\"ultra\""),
            Contains(codex, "\"store\":false"));
  StrBuf promptedBuf = Responses_BuildRequest(&arena, &model, &context, &options,
                                              ResponsesDialect::ChatGptCodex);
  CHECK(Contains(StrBuf_View(&promptedBuf), "\"instructions\":\"be brief\""));
  ArenaRelease(&arena);
}

void TestRequestTools() {
  Arena arena = ArenaCreate();
  Model model = TestModel();
  ToolDef tools[3] = {};
  tools[0].Name = SVL("read");
  tools[0].Description = SVL("read a file");
  tools[0].ParamsJsonSchema =
      SVL("{ \"type\" : \"object\", \"properties\" : { \"path\" : { \"type\" : "
          "\"string\" } } }");
  tools[1].Name = SVL("broken");
  tools[1].Description = SVL("bad schema");
  tools[1].ParamsJsonSchema = SVL("not json");
  tools[2].Name = SVL("permission_decision");
  tools[2].Description = SVL("Return the automatic permission review decision.");
  tools[2].ParamsJsonSchema =
      SVL("{\"type\":\"object\",\"additionalProperties\":false}");

  Message messages[] = {Message_User(&arena, SVL("go"))};
  LlmContext context = {};
  context.Messages = messages;
  context.MessageCount = 1;
  context.Tools = tools;
  context.ToolCount = 3;
  StreamOptions options = {};
  options.Profile.Effort = ModelEffort::High;

  StrBuf request = Responses_BuildRequest(&arena, &model, &context, &options);
  StrView body = StrBuf_View(&request);
  CHECK_ALL(Contains(body, "\"reasoning\":{\"effort\":\"high\""),
            Contains(body, "\"tool_choice\":\"auto\""),
            Contains(body, "\"parallel_tool_calls\":true"),
            Contains(body, "\"strict\":false"));
  CHECK_ALL(Contains(body, "{\"type\":\"function\",\"name\":\"read\""),
            Contains(body, "\"strict\":false"),
            !Contains(body, "\"function\":{\"name\""));
  CHECK_ALL(Contains(body,
                     "\"parameters\":{\"type\":\"object\",\"properties\":{\"path\""
                     ":{\"type\":\"string\"}}}"),
            Contains(body,
                     "\"parameters\":{\"type\":\"object\",\"properties\":{}}"));

  StreamOptions reviewer = {};
  reviewer.Request.ToolChoice = LlmToolChoice::NamedFunction;
  reviewer.Request.ToolName = SVL("permission_decision");
  reviewer.Request.StrictTools = true;
  reviewer.Request.DisableParallelToolCalls = true;
  StrBuf reviewerRequest =
      Responses_BuildRequest(&arena, &model, &context, &reviewer);
  StrView reviewerBody = StrBuf_View(&reviewerRequest);
  CHECK_ALL(
      Contains(reviewerBody,
               "\"tool_choice\":{\"type\":\"function\","
               "\"name\":\"permission_decision\"}"),
      Contains(reviewerBody,
               "\"type\":\"function\",\"name\":\"permission_decision\""),
      Contains(reviewerBody, "\"parallel_tool_calls\":false"),
      Contains(reviewerBody, "\"strict\":true"),
      !Contains(reviewerBody, "\"tool_choice\":\"auto\""),
      !Contains(reviewerBody, "\"parallel_tool_calls\":true"),
      !Contains(reviewerBody, "\"strict\":false"));

  context.ToolCount = 0;
  StrBuf toolless = Responses_BuildRequest(&arena, &model, &context, &options);
  CHECK(!Contains(StrBuf_View(&toolless), "\"tools\":["));
  ArenaRelease(&arena);
}

void TestRequestMessageShapes() {
  Arena arena = ArenaCreate();
  Model model = TestModel();

  Message withImage = Message_User(&arena, SVL("look"));
  Array_Push(&withImage.Content, Content_Image(SVL("QUJD"), SVL("image/png")));

  Message assistant = Message_AssistantEmpty(&arena);
  assistant.Provider = SVL("openrouter");
  assistant.Model = SVL("test-model");
  Content thinking = Content_Thinking(SVL("summary text"));
  thinking.Signature =
      SVL("{\"type\":\"reasoning\",\"id\":\"rs_1\",\"encrypted_content\":\"xx\"}");
  Array_Push(&assistant.Content, thinking);
  Content text = Content_Text(SVL("calling"));
  text.Signature = SVL("{\"id\":\"msg_1\",\"phase\":\"final\"}");
  Array_Push(&assistant.Content, text);
  Content call = Content_ToolCall(SVL("call_1"), SVL("read"),
                                  SVL("{\"path\":\"a.txt\"}"));
  call.Signature = SVL("fc_1");
  Array_Push(&assistant.Content, call);

  Message toolResult =
      Message_ToolResult(&arena, SVL("call_1"), SVL("read"), SVL("body"), false);

  Message errored = Message_AssistantEmpty(&arena);
  Array_Push(&errored.Content, Content_Text(SVL("half a thought")));
  errored.Stop = StopReason::Error;

  Message thinkingOnly = Message_AssistantEmpty(&arena);
  thinkingOnly.Provider = SVL("openrouter");
  thinkingOnly.Model = SVL("test-model");
  Array_Push(&thinkingOnly.Content, Content_Thinking(SVL("mulling")));

  Message messages[] = {withImage, assistant, toolResult, errored, thinkingOnly};
  LlmContext context = {};
  context.Messages = messages;
  context.MessageCount = 5;

  StrBuf request = Responses_BuildRequest(&arena, &model, &context, nullptr);
  StrView body = StrBuf_View(&request);
  CHECK_ALL(Contains(body, "{\"type\":\"input_text\",\"text\":\"look\"}"),
            Contains(body,
                     "{\"type\":\"input_image\",\"detail\":\"auto\",\"image_url\":"
                     "\"data:image/png;base64,QUJD\"}"));
  CHECK(Contains(body,
                 "{\"type\":\"reasoning\",\"id\":\"rs_1\",\"encrypted_content\""
                 ":\"xx\"}"));
  CHECK_ALL(Contains(body,
                     "{\"type\":\"message\",\"role\":\"assistant\",\"status\":"
                     "\"completed\",\"id\":\"msg_1\",\"phase\":\"final\""),
            Contains(body,
                     "{\"type\":\"output_text\",\"text\":\"calling\","
                     "\"annotations\":[]}"));
  CHECK(Contains(body,
                 "{\"type\":\"function_call\",\"id\":\"fc_1\",\"call_id\":"
                 "\"call_1\",\"name\":\"read\",\"arguments\":\"{\\\"path\\\":"
                 "\\\"a.txt\\\"}\"}"));
  CHECK(Contains(body,
                 "{\"type\":\"function_call_output\",\"call_id\":\"call_1\","
                 "\"output\":\"body\"}"));
  CHECK_ALL(!Contains(body, "mulling"), !Contains(body, "half a thought"));

  Model other = model;
  other.Id = SVL("other-model");
  StrBuf foreign = Responses_BuildRequest(&arena, &other, &context, nullptr);
  StrView foreignBody = StrBuf_View(&foreign);
  CHECK_ALL(!Contains(foreignBody, "rs_1"), !Contains(foreignBody, "msg_1"),
            !Contains(foreignBody, "\"id\":\"fc_1\""),
            Contains(foreignBody, "\"id\":\"msg_clippi_1_1\""),
            Contains(foreignBody, "\"text\":\"calling\""));
  ArenaRelease(&arena);
}

void TestStreamText() {
  Arena arena = ArenaCreate();
  EventLog log = MakeLog(&arena);
  Message message = Message_AssistantEmpty(&arena);
  ResponsesParse state = {};
  ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});

  FeedByByte(
      &state,
      "event: response.created\n"
      "data: {\"type\":\"response.created\",\"response\":{\"id\":\"resp_1\"}}\n\n"
      "data: {\"type\":\"response.output_item.added\",\"output_index\":0,"
      "\"item\":{\"type\":\"message\",\"id\":\"msg_1\",\"phase\":\"final\"}}\n\n"
      "data: {\"type\":\"response.output_text.delta\",\"output_index\":0,"
      "\"delta\":\"Hel\"}\n\n"
      "data: {\"type\":\"response.output_text.delta\",\"output_index\":0,"
      "\"delta\":\"lo\"}\n\n"
      "data: {\"type\":\"response.output_item.done\",\"output_index\":0,"
      "\"item\":{\"type\":\"message\",\"id\":\"msg_1\",\"phase\":\"final\","
      "\"content\":[{\"type\":\"output_text\",\"text\":\"Hello\"}]}}\n\n"
      "data: {\"type\":\"response.completed\",\"response\":{\"usage\":"
      "{\"input_tokens\":120,\"output_tokens\":8,\"total_tokens\":128,"
      "\"input_tokens_details\":{\"cached_tokens\":100},"
      "\"output_tokens_details\":{\"reasoning_tokens\":3}}}}\n\n");
  ResponsesParse_Finish(&state);

  CHECK_ALL(ResponsesParse_SawTerminal(&state), state.Stop == StopReason::Stop,
            !state.SawError);
  CHECK_ALL(message.Content.Count == 1,
            StrView_EqCStr(message.Content.Data[0].Text, "Hello"),
            StrView_EqCStr(StrBuf_View(&log.Text), "Hello"));
  CHECK(StrView_EqCStr(message.Content.Data[0].Signature,
                       "{\"id\":\"msg_1\",\"phase\":\"final\"}"));
  CHECK_ALL(CountKind(&log, StreamEventKind::TextStart) == 1,
            CountKind(&log, StreamEventKind::TextEnd) == 1,
            CountKind(&log, StreamEventKind::TextDelta) == 2);
  CHECK_ALL(state.Use.Input == 20, state.Use.CacheRead == 100,
            state.Use.Output == 8, state.Use.Reasoning == 3,
            state.Use.TotalTokens == 128);

  ResponsesParse_Finish(&state);
  CHECK(message.Content.Count == 1);
  ArenaRelease(&arena);
}

void TestStreamReasoningAndTools() {
  Arena arena = ArenaCreate();
  EventLog log = MakeLog(&arena);
  Message message = Message_AssistantEmpty(&arena);
  ResponsesParse state = {};
  ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});

  FeedByByte(
      &state,
      "data: {\"type\":\"response.output_item.added\",\"output_index\":0,"
      "\"item\":{\"type\":\"reasoning\",\"id\":\"rs_1\"}}\n\n"
      "data: {\"type\":\"response.reasoning_summary_text.delta\","
      "\"output_index\":0,\"delta\":\"think\"}\n\n"
      "data: {\"type\":\"response.reasoning_summary_part.done\","
      "\"output_index\":0}\n\n"
      "data: {\"type\":\"response.reasoning_summary_text.delta\","
      "\"output_index\":0,\"delta\":\"more\"}\n\n"
      "data: {\"type\":\"response.output_item.done\",\"output_index\":0,"
      "\"item\":{\"type\":\"reasoning\",\"id\":\"rs_1\","
      "\"encrypted_content\":\"ENC\",\"summary\":[{\"type\":"
      "\"summary_text\",\"text\":\"think\"},{\"type\":\"summary_text\","
      "\"text\":\"more\"}]}}\n\n"
      "data: {\"type\":\"response.output_item.added\",\"output_index\":1,"
      "\"item\":{\"type\":\"function_call\",\"id\":\"fc_1\",\"call_id\":"
      "\"call_a\",\"name\":\"read\"}}\n\n"
      "data: {\"type\":\"response.function_call_arguments.delta\","
      "\"output_index\":1,\"delta\":\"{\\\"p\"}\n\n"
      "data: {\"type\":\"response.function_call_arguments.delta\","
      "\"output_index\":1,\"delta\":\"\\\":1}\"}\n\n"
      "data: {\"type\":\"response.output_item.done\",\"output_index\":1,"
      "\"item\":{\"type\":\"function_call\",\"id\":\"fc_1\",\"call_id\":"
      "\"call_a\",\"name\":\"read\",\"arguments\":\"{\\\"p\\\":1}\"}}\n\n"
      "data: {\"type\":\"response.completed\",\"response\":{}}\n\n");
  ResponsesParse_Finish(&state);

  CHECK_ALL(state.Stop == StopReason::ToolUse, state.SawTool,
            message.Content.Count == 2);
  CHECK_ALL(message.Content.Data[0].Kind == ContentKind::Thinking,
            StrView_EqCStr(message.Content.Data[0].Text, "think\n\nmore"));
  CHECK_ALL(Contains(message.Content.Data[0].Signature, "\"encrypted_content\""),
            Contains(message.Content.Data[0].Signature, "ENC"),
            Contains(message.Content.Data[0].Signature, "\"type\":\"reasoning\""));
  CHECK_ALL(message.Content.Data[1].Kind == ContentKind::ToolCall,
            StrView_EqCStr(message.Content.Data[1].ToolId, "call_a"),
            StrView_EqCStr(message.Content.Data[1].ToolName, "read"),
            StrView_EqCStr(message.Content.Data[1].ToolArgsJson, "{\"p\":1}"),
            StrView_EqCStr(message.Content.Data[1].Signature, "fc_1"));
  CHECK_ALL(CountKind(&log, StreamEventKind::ThinkingStart) == 1,
            CountKind(&log, StreamEventKind::ThinkingEnd) == 1,
            CountKind(&log, StreamEventKind::ToolCallStart) == 1,
            CountKind(&log, StreamEventKind::ToolCallEnd) == 1,
            StrView_EqCStr(StrBuf_View(&log.Thinking), "think\n\nmore"),
            StrView_EqCStr(StrBuf_View(&log.Args), "{\"p\":1}"));
  ArenaRelease(&arena);
}

void TestStreamEdgeCases() {
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(
        &state,
        SVL("data: {\"type\":\"response.completed\",\n"
            "data: \"response\":{}}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(ResponsesParse_SawTerminal(&state), !state.SawError,
              state.Stop == StopReason::Stop);
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(
        &state,
        SVL("data: {\"type\":\"response.output_item.added\",\"output_index\":0,"
            "\"item\":{\"type\":\"message\",\"id\":\"msg_mem\"}}\n\n"));
    usize before = arena.Used;
    for (u32 i = 0; i < 500; i++) {
      ResponsesParse_Feed(
          &state,
          SVL("data: {\"type\":\"response.output_text.delta\","
              "\"output_index\":0,\"delta\":\"a\"}\n\n"));
    }
    usize after = arena.Used;
    ResponsesParse_Feed(
        &state,
        SVL("data: {\"type\":\"response.completed\",\"response\":{}}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(ResponsesParse_SawTerminal(&state), after - before < 32768,
              message.Content.Count == 1,
              message.Content.Data[0].Text.Length == 500);
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(
        &state,
        SVL("data: {\"type\":\"response.incomplete\",\"response\":"
            "{\"incomplete_details\":{\"reason\":\"max_output_tokens\"}}}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(state.Stop == StopReason::Length, !state.SawError,
              ResponsesParse_SawTerminal(&state));
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(
        &state,
        SVL("data: {\"type\":\"response.incomplete\",\"response\":"
            "{\"incomplete_details\":{\"reason\":\"content_filter\"}}}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(state.SawError, state.Stop == StopReason::Error,
              StrView_EqCStr(state.Error, "content_filter"));
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(&state,
                        SVL("data: {\"type\":\"response.failed\",\"response\":"
                            "{\"error\":{\"message\":\"rate limited\"}}}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(state.SawError, ResponsesParse_SawTerminal(&state),
              StrView_EqCStr(state.Error, "rate limited"));
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(&state, SVL("data: {\"type\":\"error\",\"message\":"
                                    "\"stream broke\"}\n\n"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(state.SawError, state.Stop == StopReason::Error,
              !ResponsesParse_SawTerminal(&state),
              StrView_EqCStr(state.Error, "stream broke"));
    ArenaRelease(&arena);
  }
  {
    Arena arena = ArenaCreate();
    EventLog log = MakeLog(&arena);
    Message message = Message_AssistantEmpty(&arena);
    ResponsesParse state = {};
    ResponsesParse_Init(&state, &arena, &message, StreamSink{&log, OnEvent});
    ResponsesParse_Feed(
        &state,
        SVL(": keepalive\n"
            "event: response.output_text.delta\n"
            "data: not json\n\n"
            "data: []\n\n"
            "data: {\"type\":\"response.output_item.added\",\"output_index\":7,"
            "\"item\":{\"type\":\"web_search_call\",\"id\":\"ws_1\"}}\n\n"
            "data: {\"type\":\"response.output_item.added\",\"output_index\":0,"
            "\"item\":{\"type\":\"message\",\"id\":\"msg_1\"}}\n\n"
            "data: {\"type\":\"response.output_text.delta\",\"output_index\":0,"
            "\"delta\":\"partial\"}\n\n"
            "data: {\"type\":\"response.output_te"));
    ResponsesParse_Finish(&state);
    CHECK_ALL(!ResponsesParse_SawTerminal(&state), !state.SawError,
              message.Content.Count == 1,
              StrView_EqCStr(message.Content.Data[0].Text, "partial"),
              CountKind(&log, StreamEventKind::TextEnd) == 1);
    ArenaRelease(&arena);
  }
}

void TestModelsCatalog() {
  Arena arena = ArenaCreate();
  ResponsesEndpoint endpoint = {};
  endpoint.Id = SVL("openrouter");
  endpoint.BaseUrl = SVL("https://example.test");

  ProviderModelList list = {};
  CHECK(Responses_ParseModelsResponse(
      &arena, &endpoint,
      SVL("{\"data\":["
          "{\"id\":\"anthropic/known\",\"name\":\"Known Model\","
          "\"context_length\":128000,\"supported_parameters\":[\"tools\","
          "\"reasoning\"],\"reasoning\":{\"supported_efforts\":[\"low\","
          "\"max\"],\"default_effort\":\"max\"}},"
          "{\"id\":\"qwen/text\",\"context_window\":32768,"
          "\"supported_parameters\":[\"tools\"]},"
          "{\"id\":\"vendor/audio\",\"supported_parameters\":[\"tools\"],"
          "\"architecture\":{\"input_modalities\":[\"audio\"],"
          "\"output_modalities\":[\"text\"]}},"
          "{\"id\":\"vendor/no-tools\",\"supported_parameters\":[]}"
          "]}"),
      &list));
  CHECK_ALL(list.Status == ProviderModelListStatus::Success, list.Count == 2);
  CHECK_ALL(StrView_EqCStr(list.Models[0].Id, "anthropic/known"),
            StrView_EqCStr(list.Models[0].Name, "Known Model"),
            list.Models[0].ContextWindow == 128000,
            Model_SupportsEffort(&list.Models[0], ModelEffort::Low),
            !Model_SupportsEffort(&list.Models[0], ModelEffort::Medium),
            Model_SupportsEffort(&list.Models[0], ModelEffort::Max),
            list.Models[0].DefaultEffort == ModelEffort::Max,
            Model_MetadataIsValid(&list.Models[0]));
  CHECK_ALL(StrView_EqCStr(list.Models[1].Id, "qwen/text"),
            StrView_EqCStr(list.Models[1].Name, "qwen/text"),
            list.Models[1].ContextWindow == 32768,
            !list.Models[1].Reasoning, list.Models[1].EffortMask == 0,
            Model_MetadataIsValid(&list.Models[1]));

  ProviderModelList bad = {};
  CHECK(!Responses_ParseModelsResponse(&arena, &endpoint, SVL("[]"), &bad));
  CHECK(bad.Status == ProviderModelListStatus::Failed);
  CHECK(!Responses_ParseModelsResponse(&arena, &endpoint,
                                       SVL("{\"data\":[{}]}"), &bad));
  CHECK(bad.Error.Length != 0);

  ResponsesEndpoint openaiEndpoint = {};
  openaiEndpoint.Id = SVL("openai");
  openaiEndpoint.BaseUrl = SVL("https://api.openai.com/v1");
  openaiEndpoint.Dialect = ResponsesDialect::OpenAI;
  ProviderModelList openaiList = {};
  CHECK(Responses_ParseModelsResponse(
      &arena, &openaiEndpoint,
      SVL("{\"object\":\"list\",\"data\":["
          "{\"id\":\"gpt-6.1-sol\",\"object\":\"model\",\"owned_by\":\"openai\"},"
          "{\"id\":\"gpt-6-luna\",\"object\":\"model\",\"owned_by\":\"openai\"}"
          "]}"),
      &openaiList));
  CHECK_ALL(openaiList.Status == ProviderModelListStatus::Success,
            openaiList.Count == 2,
            StrView_EqCStr(openaiList.Models[0].Id, "gpt-6.1-sol"),
            StrView_EqCStr(openaiList.Models[1].Id, "gpt-6-luna"));
  ArenaRelease(&arena);
}

bool HasHeader(const HttpHeader* headers, u32 count, const char* name,
               const char* value) {
  for (u32 i = 0; i < count; i++) {
    if (StrView_EqCStr(headers[i].Name, name) &&
        StrView_EqCStr(headers[i].Value, value))
      return true;
  }
  return false;
}

bool HasHeaderName(const HttpHeader* headers, u32 count, const char* name) {
  for (u32 i = 0; i < count; i++) {
    if (StrView_EqCStr(headers[i].Name, name)) return true;
  }
  return false;
}

void TestCacheAffinity() {
  Arena arena = ArenaCreate();
  Model model = TestModel();
  Message messages[] = {Message_User(&arena, SVL("hi"))};
  LlmContext context = {};
  context.Messages = messages;
  context.MessageCount = 1;
  StreamOptions options = {};

  CHECK(Responses_NormalizeCacheKey(SVL("")).Length == 0);
  CHECK(Responses_NormalizeCacheKey(SVL("   ")).Length == 0);
  CHECK(Responses_NormalizeCacheKey(SVL("bad\r\nheader")).Length == 0);
  CHECK(Responses_NormalizeCacheKey(SVL("has space")).Length == 0);
  CHECK(StrView_EqCStr(Responses_NormalizeCacheKey(SVL("  sess-42  ")),
                       "sess-42"));
  StrView longKey = SVL(
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef-extra");
  StrView clamped = Responses_NormalizeCacheKey(longKey);
  CHECK(clamped.Length == 64);

  StrBuf omitted = Responses_BuildRequest(&arena, &model, &context, &options,
                                          ResponsesDialect::OpenAI);
  CHECK(!Contains(StrBuf_View(&omitted), "prompt_cache_key"));

  options.Request.PromptCacheKey = SVL("bad\nkey");
  StrBuf rejected = Responses_BuildRequest(&arena, &model, &context, &options,
                                           ResponsesDialect::OpenAI);
  CHECK(!Contains(StrBuf_View(&rejected), "prompt_cache_key"));

  options.Request.PromptCacheKey = SVL("sess-abc-123");
  StrBuf openRouterReq = Responses_BuildRequest(
      &arena, &model, &context, &options, ResponsesDialect::OpenRouter);
  StrBuf openAiReq = Responses_BuildRequest(&arena, &model, &context, &options,
                                            ResponsesDialect::OpenAI);
  StrBuf codexReq = Responses_BuildRequest(&arena, &model, &context, &options,
                                           ResponsesDialect::ChatGptCodex);
  CHECK_ALL(Contains(StrBuf_View(&openRouterReq),
                     "\"prompt_cache_key\":\"sess-abc-123\""),
            Contains(StrBuf_View(&openAiReq),
                     "\"prompt_cache_key\":\"sess-abc-123\""),
            Contains(StrBuf_View(&codexReq),
                     "\"prompt_cache_key\":\"sess-abc-123\""));

  ProviderAuth auth = {SVL("tok"), SVL("acct-1")};
  HttpHeader headers[RESPONSES_HEADER_CAPACITY];
  u32 count = 0;
  StrView err = {};

  CHECK(Responses_BuildHeaders(&arena, auth, ResponsesDialect::OpenRouter, true,
                               SVL("sess-abc-123"), headers, &count, &err));
  CHECK(HasHeader(headers, count, "x-session-id", "sess-abc-123"));
  CHECK(!HasHeaderName(headers, count, "session-id"));

  CHECK(Responses_BuildHeaders(&arena, auth, ResponsesDialect::ChatGptCodex,
                               true, SVL("sess-abc-123"), headers, &count,
                               &err));
  CHECK(HasHeader(headers, count, "session-id", "sess-abc-123"));
  CHECK(HasHeader(headers, count, "thread-id", "sess-abc-123"));
  CHECK(!HasHeaderName(headers, count, "x-session-id"));

  CHECK(Responses_BuildHeaders(&arena, auth, ResponsesDialect::OpenAI, true,
                               SVL("sess-abc-123"), headers, &count, &err));
  CHECK(!HasHeaderName(headers, count, "session-id"));
  CHECK(!HasHeaderName(headers, count, "thread-id"));
  CHECK(!HasHeaderName(headers, count, "x-session-id"));

  CHECK(Responses_BuildHeaders(&arena, auth, ResponsesDialect::ChatGptCodex,
                               true, SVL("bad\r\nkey"), headers, &count, &err));
  CHECK(!HasHeaderName(headers, count, "session-id"));
  CHECK(!HasHeaderName(headers, count, "thread-id"));

  ArenaRelease(&arena);
}

}

void TestResponses() {
  TestUrls();
  TestRequestBasics();
  TestCacheAffinity();
  TestRequestTools();
  TestRequestMessageShapes();
  TestStreamText();
  TestStreamReasoningAndTools();
  TestStreamEdgeCases();
  TestModelsCatalog();
}
