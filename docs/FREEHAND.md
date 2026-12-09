# Freehand Exploration & Benchmarks

Clippi is an independent, native C++23 exploration of the ideas in
[*Freehand: The Bitter Lesson Comes to Agent Harnesses*](https://arxiv.org/abs/2612.02442)
(Zeng et al., 2026; reference Python implementation:
[microsoft/FreeHand](https://github.com/microsoft/FreeHand)).

The paper's core thesis is simple: mainstream coding-agent harnesses hardcode
workflows, sprawling tool suites, fixed command timeouts, and automatic
threshold compaction before the model ever sees the task. For frontier models,
those presets become a cage. Freehand reduces the harness to three primitives:
**a shell, editable working context, and a usage meter** — and leaves the rest
to the model.

Clippi tests how far that thesis goes inside a minimal, zero-STL native binary
(~1.56 MB on Windows, **16.7 MB peak RSS / 4.4 MB private memory** per live
session) across Windows, macOS, and Linux.

## Paper ideas in Clippi

| Paper concept | Clippi implementation |
| --- | --- |
| Minimal, non-prescriptive prompt | Short `prompts/system.md` (~10 lines) describing only available tools and mechanics; no rigid step-by-step workflow. |
| Shell as the primary actuator | `shell` (Git Bash on Windows with PowerShell fallback, `/bin/bash -lc` on macOS/Linux) with **no default timeout** — the model supplies `timeout_ms` per call (up to 3,600,000 ms). Large output keeps the tail (2,000 lines / 50 KiB) and spills the full log to `<session>/shell-<hex>.log`. |
| Long-lived / overlapped shell work | `persistent_shell` manages up to 8 piped cross-turn sessions (`start`, `write`, `read`, `wait_any`, `kill`, `list`) with a 256 KiB ring buffer per session, `until` substring wake triggers, and multi-session multiplexing. |
| Model-editable working context | `FreehandContextExtension` (`src/app/freehand_context.{h,cpp}`) materializes `<session>/context.json` (or `/tmp/clippi-context-<hex>.json` under `--no-session`) with read-only per-message `idx`, `tokens`, `prefix_tokens`, and `cached` metadata plus `[context.json applied: ...]` prefix-preservation feedback on edit. No automatic compaction runs behind the model's back. |
| Live usage meter | A one-line `[meter]` footer appended to the last tool result of each turn reporting turn number, context fill (`tokens/window (%)`), per-turn cache hit rate, cumulative tokens/cache/output, and elapsed time. |

## What we learned in practice

Building and benchmarking a Freehand harness surfaced a few engineering details
that matter a lot for real-world reliability and cost:

1. **Preserve prompt caching when `context.json` is untouched.**
   Clippi hashes the JSON it writes (`SHA-256`). If the model does not modify
   `context.json`, the harness skips reloading and sends the exact in-memory
   turn history verbatim, preserving provider prefix caches (`88.1%` cache hit
   rate across the 89-task TB2 sweep). Encrypted reasoning blocks (`Content::Signature`)
   are stored out-of-band behind stable `sig_<id>` placeholders so edits to
   other turns do not corrupt thinking replay.

2. **Editable `context.json` gives vision for free.**
   Because `context.json` supports image entries, frontier models autonomously
   attached local PNG/JPEG files via `shell` to solve visual Terminal-Bench 2.0
   tasks (`chess-best-move`, `code-from-image`, `path-tracing`) with zero
   dedicated image-reading tool.

3. **Explicit `persistent_shell` exit contracts prevent subtle daemon bugs.**
   Early TB2 runs failed 3 daemon tasks (`kv-store-grpc`, `pypi-server`,
   `install-windows-3.11`) because the model started long-lived services inside
   `persistent_shell`, verified them, and exited — and Clippi's cleanup killed
   every active `persistent_shell` child on shutdown. Making the exit lifecycle
   explicit in `prompts/system.md` and the `persistent_shell` tool description
   (instructing the model to detach persistent daemons via `shell` with
   `nohup`/`setsid` and redirected stdio) eliminated the bug without adding
   cross-platform daemon-tracking scaffolding.

4. **Model-controlled `timeout_ms` eliminates harness timeouts.**
   Giving the model an explicit `timeout_ms` parameter with no hidden default
   cutoff dropped harness timeouts from 2 to **0** across the 89-task sweep
   (`timeout_ms` was set explicitly 477 times across 74 tasks).

5. **OS sandboxing fits cleanly underneath a minimal tool surface.**
   Because every file and network action funnels through `shell` /
   `persistent_shell`, enforcing Seatbelt (`sandbox-exec`) on macOS, Landlock +
   `no_new_privs` on Linux, and restricted tokens + hardened Job Objects on
   Windows requires no per-tool policy duplication (`--permission-mode yolo`
   bypasses the sandbox for container benchmarks).

## Live session footprint

Measured locally on Windows x86_64 by running the exact same non-interactive
repo-inspection prompt (*"List the subdirectories under `src/` and read
`src/app/freehand_context.h`. In 2 sentences, summarize the layout and what
`FreehandContextExtension` tracks."*) inside a Win32 Job Object. Main-process
peaks come from `GetProcessMemoryInfo` (`PeakWorkingSetSize` and
`PeakPagefileUsage`), tree private commit comes from `PeakJobMemoryUsed`, and
tree RSS is sampled across all job PIDs every 25 ms:

| CLI | Binary size | Main peak RSS | Main private | Tree peak RSS | Tree private | Max procs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Clippi 0.5.0** | **1.56 MB** | **16.7 MB** | **3.2 MB** | **25.1 MB** | **5.8 MB** | **2** |
| Codex CLI 0.173.0 | 377.14 MB | 133.9 MB | 68.9 MB | 421.0 MB | 380.4 MB | 16 |
| GitHub Copilot CLI 1.0.122 | 200.06 MB | 272.5 MB | 221.0 MB | 279.9 MB | 263.5 MB | 5 |

- **8–16× lower main-process RSS** and **45–65× lower process-tree private
  memory** per active session than Codex CLI and GitHub Copilot CLI.
- **Binary size** counts the main executable only (`clippi.exe` statically links
  both the MSVC CRT and libcurl 8.11.1 with no companion binaries; Codex also
  ships companion `codex-code-mode-host.exe` and `codex-exec-server.exe`).
- **Release archives (`v0.5.0`):** `689 KB` (`Darwin-arm64.tar.gz`), `829 KB`
  (`Windows-x86_64.zip`), `892 KB` (`Linux-x86_64.tar.gz`).
- **CLI startup (`--help`, median of 10 warm runs):** Clippi `19.8 ms` (`7.6 MB`
  RSS) vs. Codex `35.7 ms` (`15.5 MB`), Copilot `120.4 ms` (`62.7 MB`), Claude
  Code `2.1.335` `122.2 ms` (`92.9 MB`; `402.47 MB` binary).
- Verify Clippi's peak RSS on any run with `CLIPPI_PRINT_MEM=1`.

## Terminal-Bench 2.0 results

Evaluated with `openai/gpt-6.1-terra` (`effort=medium`) using a static musl
Linux build of Clippi (`--no-session --permission-mode yolo`) driven by Harbor.

### Full 89-task sweep

| Metric | Result |
| --- | --- |
| Overall pass rate | **72 / 89** (80.9%) |
| Scorable pass rate | **72 / 85** (84.7%) |
| Harness timeouts / crashes | **0** |
| Total input tokens (cache hit) | **11.60M** (`88.1%` cached) |
| Total output tokens | **304.9k** |
| Total API cost (89-task run) | **$3.42** |

*Notes:* 4 of the 89 tasks failed outside the harness: 2 provider safety blocks
(`break-filter-js-from-html`, `vulnerable-secret`) and 2 upstream Debian
`bullseye-security` 404 errors in task verifier scripts (`qemu-alpine-ssh`,
`qemu-startup`). The initial 89-task run scored 70/89 before the
`persistent_shell` exit-lifecycle clarification (`f5abd48`), which recovered 2
of the 3 affected daemon tasks (`kv-store-grpc`, `pypi-server`) on retest. An
audit of all 13 remaining misses found 0 harness bugs (`12/13` peaked below
40k context).

### Head-to-head vs. Codex CLI (20 identical TB2 tasks)

Sliced to the exact same 20 Terminal-Bench 2.0 tasks under
`openai/gpt-6.1-terra` (`effort=medium`):

| Metric | Clippi | Codex CLI | Comparison |
| --- | ---: | ---: | --- |
| Pass rate | **17 / 20** (85%) | 17 / 20 (85%) | Exact tie (same 17 passes, same 3 misses) |
| Input tokens | **2.22M** | 10.29M | **4.6× fewer** |
| Uncached input tokens | **301k** | 536k | **44% fewer** |
| Output tokens | **48.3k** | 79.4k | **39% fewer** |
| Est. API cost | **$0.71** | $1.55 | **2.2× cheaper** |
| Container setup time | **34s** | 3,085s | **91× faster** |
| Task execution time | **2,615s** | 2,768s | **5.5% faster** |
| Total wall time | **2,650s** | 5,853s | **2.2× faster** |
