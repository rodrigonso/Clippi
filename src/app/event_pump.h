#pragma once

#include "app/extensions.h"
#include "app/runtime.h"

struct HarnessEventPump {
  AgentHarnessWatch Watch;
  AgentHarness* Harness;
  Tui* TuiView;
  HarnessEventSink Sink;
  AppExtensions* Extensions;
  Arena CompletionMem;
  Array<StrView> LiveToolEnds;
  Thread Worker;
  Mutex WatchGuard;
  CondVar TurnEndCv;
  u64 CompletedTurns;
  bool WatchGuardInitialized;
  bool StopRequested;
  bool Exited;
  bool Started;
};

SessionResult StartHarnessEventPump(AgentHarness* harness,
                                    HarnessEventSink sink, Tui* tuiView,
                                    HarnessEventPump* pump,
                                    AppExtensions* extensions = nullptr);
void StopHarnessEventPump(HarnessEventPump* pump);
u64 HarnessEventPump_CompletedTurns(HarnessEventPump* pump);
void HarnessEventPump_WaitTurnEnd(HarnessEventPump* pump, u64 targetTurn);

struct HarnessJsonWriter {
  void* User;
  bool (*Write)(void* user, StrView line);
};

struct HarnessJsonOutput {
  AgentHarness* Harness;
  AppExtensions* Extensions;
  Arena Scratch;
  HarnessJsonWriter Writer;
  SessionResult Failure;
  bool Started;
};

SessionResult StartHarnessJsonOutput(AgentHarness* harness,
                                     HarnessJsonOutput* output,
                                     HarnessJsonWriter writer = {},
                                     AppExtensions* extensions = nullptr);
SessionResult FinishHarnessJsonOutput(HarnessJsonOutput* output,
                                      SessionResult result);

void ReplSink(void* user, const AgentHarnessEvent* ev);

void ReportHarnessResult(SessionResult result);
