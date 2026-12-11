#pragma once

#include "app/runtime.h"

AppCommandHandlers RuntimeCommandHandlers(InteractiveRuntime* rt);

bool RuntimeResetSession(InteractiveRuntime* rt, const AppCommandUx* ux);

TuiCommandSpec* RuntimeCommandCatalog(InteractiveRuntime* rt, Arena* arena,
                                      u32* count);
AppCommandConcurrency RuntimeCommandConcurrency(InteractiveRuntime* rt,
                                                const AppCommand* command);

AppCommandHandlerResult HandleMemoryCommand(void* user, const AppCommandUx* ux,
                                            StrView arguments);
AppCommandHandlerResult HandleDreamCommand(void* user, const AppCommandUx* ux,
                                           StrView arguments);
