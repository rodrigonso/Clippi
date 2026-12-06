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

Clippi tests how far that thesis goes inside a minimal, zero-STL, ~12 MB RSS
native binary across Windows, macOS, and Linux.

## Paper ideas in Clippi

| Paper concept | Clippi implementation |
| --- | --- |
| Minimal, non-prescriptive prompt | Short `prompts/system.md` (~10 lines) describing only available tools and mechanics; no rigid step-by-step workflow. |
| Shell as the primary actuator | `shell` (PowerShell on Windows, `/bin/bash -lc` on macOS/Linux) with **no default timeout** — the model supplies `timeout_ms` per call (up to 3,600,000 ms). Large output keeps the tail (2,000 lines / 50 KiB) and spills the full log to `<session>/shell-<hex>.log`. |
| Long-lived / overlapped shell work | `persistent_shell` manages up to 8 piped cross-turn sessions (`start`, `write`, `read`, `kill`, `list`) with a 256 KiB ring buffer per session. |
| Model-editable working context | `FreehandContextExtension` (`src/app/freehand_context.{h,cpp}`) materializes `<session>/context.json` (or `/tmp/clippi-context-<hex>.json` under `--no-session`). No automatic compaction runs behind the model's back. |
| Live usage meter | A one-line `[meter]` footer appended to the last tool result of each turn reporting turn number, context size, cumulative tokens/cache/output, and elapsed time. |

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
