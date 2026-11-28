# Architecture and Core SDK

## Module layout

```text
src/
  base/     Arena (virtual reserve/commit/trim), Array<T>, UTF-8 StrView/StrBuf,
            config/file I/O, process file locks, threads, sysinfo (no C++ std)
  json/     arena DOM parser, writer, Pi-compatible JSON Schema validator
  crypto/   base64/base64url, OS CSPRNG, SHA-256
  session/  append-only v2 tree, reducer, metadata, memory + JSONL repositories
  agent/    AgentHarness, turn driver, compaction, permissions, hook chain, event JSON
  prompts/  {{placeholder}} expansion for build-time embedded prompts/*.md
  llm/      model types, OpenAI Responses builder + SSE parser, retry policy
  net/      libcurl streaming/fetch HTTP client, one-shot OAuth loopback server
  auth/     auth.json store, token cache/resolver, OpenRouter & ChatGPT OAuth PKCE
  tools/    read/write/edit/ls/find/grep/shell/ask_user, process exec, PCRE2, fs/glob/diff
  term/     raw terminal (Win32/POSIX), key decoder, cells/width, screen diff, sanitizer
  ui/       arena-backed layout tree, canvas, events/focus, widgets, multiline LineEdit
  tui/      transcript LineModel, markdown renderer, stream reveal, modals, selection, TUI
  app/      CLI entry, runtime, extensions, hooks, memory/wiki/dream, skills, commands
prompts/    prompt prose as Markdown, embedded at build time by cmake/prompts.cmake
tests/      single offline-by-default test runner (registered in tests/suites.txt)
```

## Core design

- **Zero C++ standard library, exceptions, or RTTI.** Built with `/GR- /EHs-c- /W4`
  (MSVC) or `-fno-exceptions -fno-rtti -Wall -Wextra` (Clang). All memory comes
  from bump `Arena`s; ownership of every string/array is its arena. `FFI(cond)`
  traps invariant violations. CLI dependencies are statically linked libcurl
  (Schannel / SecureTransport) and PCRE2 8-bit.
- **Durable append-only sessions.** v2 JSONL logs store a branchable tree of
  model-visible records (messages, compactions, model changes, names, labels).
  `--no-session` uses the identical in-memory repository. Missing tool results
  after a crash synthesize a transient error on replay without re-running tools.
- **Parallel tool execution & hook composition.** One `Provider` streams a turn;
  tool calls run concurrently on isolated worker arenas and commit results in
  original call order. `AgentHarnessHooks` mirrors pi's loop hooks (`BeforeRun`,
  `BeforeContext`, `ConvertToLlm`, `BeforeProvider`, `AfterProvider`,
  `RewriteToolArguments`, `BeforeTool`, `AfterTool`, `PrepareNextTurn`,
  `ShouldStopAfterTurn`, `GetSteeringMessages`, `GetFollowUpMessages`,
  `BeforeCompaction`, `BeforeNavigation`, `AfterTurn`), composed by
  `AgentHookChain` and app extensions (`src/app/extensions.h`).
- **Single chat wire protocol.** Only OpenAI's Responses API (`POST /v1/responses`),
  with `ResponsesDialect` for backend differences (ChatGPT Codex). Providers are
  registry rows (`src/app/provider_registry.cpp`).
- **Intentionally out of scope:** non-Responses vendor wire protocols,
  bidirectional stdin RPC mode, syntax highlighting, TUI undo/inline images,
  remote skill package installs, and fuzzy session search.

## Terminal UI and Markdown

Layered cleanly: `term` (modes/keys/cells/diff) → `ui` (immediate-mode arena
frame tree, bottom-up measure / top-down layout, stable IDs, focus scopes,
widgets) → `tui` (transcript, modals, command palette, agent controller).

- **Keyboard protocols:** `Term_Enter` requests kitty protocol flag 1 and xterm
  `modifyOtherKeys` level 2, normalizing legacy and enhanced sequences to one
  `KeyKind` vocabulary, and resets every mode on exit (including `atexit` and
  POSIX `SIGTERM`/`SIGHUP`).
- **Stream reveal:** `StreamReveal` decouples arrival bursts from frame redraws
  (`180`–`960` scalars/s scaled by backlog, UTF-8 boundary safe, 120 ms deadline
  when queued events wait behind text).
- **Transcript & Markdown:** `LineModel` caches per-entry wrapped rows in a
  shared lazily committed `RowsMem` arena and maintains a flat ring of visible
  rows. During assistant streaming, completed top-level markdown blocks are
  frozen incrementally (`Markdown_FindStableSplit`) so only the unfinished tail
  re-renders per tick. `Markdown_Render` scans lines directly (ATX/setext
  headings, fenced/indented code, nested/task lists, blockquotes, GFM tables,
  inline CommonMark) preserving single soft newlines and per-row wrap
  continuations. Deliberate pi divergences: no OSC 8 links (one scalar per
  cell), no syntax highlighting/LaTeX/GFM table alignment, 256-color palette
  mapped from the OS accent color.
- **Secret modals:** `ModalMem` is isolated from `SessionMem` and wiped via
  `ArenaResetSecure` on consumption, cancel, reset, and exit.

## Core SDK

`clippi_core` packages the dependency-free agent loop, permissions, compaction,
JSON/Schema, session repositories, crypto, and base utilities — **no libcurl,
PCRE2, or network dependencies**.

```powershell
.\tools\build.ps1 -CoreOnly -Examples -Test -InstallPrefix .\out\sdk
```

```sh
bash tools/build.sh --core-only --examples --test --install-prefix "$PWD/out/sdk"
```

Installs `include/clippi/` and `lib/clippi_core.lib` (`clippi_cored.lib` Debug)
or `lib/libclippi_core.a` (`libclippi_cored.a` Debug), with 15 core test suites
and [`examples/core/main.cpp`](../examples/core/main.cpp).

Compile a consumer against the installed SDK (Windows x64 VS Developer Prompt,
matching `/MT` Release or `/MDd` Debug):

```bat
cl /nologo /std:c++latest /MT /GR- /EHs-c- /Iout\sdk\include\clippi ^
  examples\core\main.cpp /Foout\consumer.obj /Feout\consumer.exe ^
  /link out\sdk\lib\clippi_core.lib psapi.lib bcrypt.lib
```

macOS:

```sh
c++ -std=c++23 -fno-exceptions -fno-rtti -Iout/sdk/include/clippi \
  -c examples/core/main.cpp -o out/consumer.o
cc out/consumer.o out/sdk/lib/libclippi_core.a -pthread -lm -o out/consumer
```

### Embedding contracts

- Source-level C++23 API (no stable ABI); rebuild SDK and consumer together.
- Embedding defaults differ from CLI: compaction and turn limits start off,
  permissions start in Yolo unless configured.
- Provider `Stream` allocates returned messages in its `arena` argument;
  close the harness before its repository and release arenas afterward.
- Read APIs: `AgentHarness_Snapshot` (metadata/tree),
  `AgentHarness_SnapshotTranscript` (compaction-aware transcript suffix),
  `AgentHarness_Watch` (future events only), `AgentHarness_WatchTranscript`
  (atomic snapshot + watch at one cursor). Presentation watches may coalesce/drop
  and report lag; `AgentHarnessConfig.Events` observes every event synchronously
  without copying (must not reenter the harness).
