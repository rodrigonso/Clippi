<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/clippi-dark.png">
    <img src="docs/assets/clippi-light.png" alt="Clippi, a pixel-art paper clip with big eyes" width="110">
  </picture>
</p>

<h1 align="center">Clippi</h1>

<p align="center">A tiny, native C++23 coding agent for Windows, macOS, and Linux — built around a shell-first harness, OS sandboxing, and zero-runtime footprint.</p>

Zero C++ standard library, zero JavaScript or Python runtime: a single native
binary whose live TLS + tool-calling session peaks at **16.7 MB RSS**
(**3.2 MB** private memory). Clippi's minimal agent loop — a shell, editable
working context, and a per-turn usage meter — draws on the ideas in
[*Freehand: The Bitter Lesson Comes to Agent Harnesses*](https://arxiv.org/abs/2612.02442),
paired with native OS sandboxing, multiplexed persistent shells, multi-wire
provider support, and first-class Windows, macOS, and Linux builds.

> [!NOTE]
> Public alpha: release builds are unsigned previews.

## Highlights

- **Single native binary** — no runtime, package manager, or helper tools.
- **Minimal shell-first toolset** — `shell` (Git Bash on Windows with
  PowerShell fallback, `/bin/bash -lc` on macOS/Linux, model-controlled
  `timeout_ms` with a 120s default), `persistent_shell` (long-lived piped
  sessions), and `ask_user`, executed in parallel per turn.
- **Self-editable context & `[meter]`** — per-turn `[meter]` usage footer plus
  an editable `context.json` so the model can prune turns or attach images on
  demand without breaking prompt caching when left unmodified.
- **OS shell sandboxing** — Seatbelt (`sandbox-exec`) on macOS, restricted
  tokens + hardened Job Objects on Windows, Landlock + `no_new_privs` on Linux
  (`--permission-mode yolo` bypasses).
- **Multi-provider, four wire protocols** — OpenAI, Anthropic, Google Gemini,
  OpenRouter, ChatGPT (device-code OAuth), Ollama, LM Studio,
  Groq, xAI, DeepSeek, Mistral, Together, Fireworks, DeepInfra, Cerebras,
  Perplexity, `models.dev` catalog sync (`clippi models sync`), and custom
  providers in `settings.json`, with OS keychain storage, secret scrubbing, and
  cross-wire safe thinking replay.
- **Durable sessions** — branchable JSONL logs with resume and fork.
- **Full-screen TUI & headless JSON mode** — plus `AGENTS.md`, Agent Skills,
  prompt templates, lifecycle hooks, and plain-Markdown per-repo memory (`/dream`).
- **Dependency-free core SDK** (`clippi_core`).

## Benchmarks

### Live session footprint (Windows x86_64)

Single non-interactive tool-calling session on the same repo-inspection prompt
(Win32 `PeakWorkingSetSize` / `PeakPagefileUsage` and Job Object process-tree
peaks):

| CLI | Binary size | Main peak RSS | Main private | Tree peak RSS | Tree private | Max procs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Clippi 0.5.0** | **1.56 MB** | **16.7 MB** | **3.2 MB** | **25.1 MB** | **5.8 MB** | **2** |
| Codex CLI 0.173.0 | 377.14 MB | 133.9 MB | 68.9 MB | 421.0 MB | 380.4 MB | 16 |
| GitHub Copilot CLI 1.0.122 | 200.06 MB | 272.5 MB | 221.0 MB | 279.9 MB | 263.5 MB | 5 |

Compressed `v0.5.0` release archives: **689 KB** (macOS arm64), **829 KB**
(Windows x86_64), **892 KB** (Linux x86_64). Verify Clippi's peak RSS on any run
with `CLIPPI_PRINT_MEM=1`.

### Terminal-Bench 2.1

Evaluated on `v0.6.4` with `deepseek-ai/DeepSeek-V4.1-Flash` (`effort=high`,
DeepInfra) via Harbor (`k=1`, all 89 tasks):

- **Full 89-task sweep:** **75/89** (**84.3%** overall, **85.2%** across 88
  verified trials), **0 harness crashes**, **$1.84** total API cost
  (**$0.021/trial**, **$0.025/pass**), **97.6%** prompt cache hit rate
  (88.3M / 90.5M input tokens), **25.9** avg turns, **526.6s** mean agent time.
- For reference on the same model and effort, the
  [HF Harness Leaderboard](https://huggingface.co/spaces/harness-hub/harness-leaderboard)
  top 5 (`k=3` on 87 tasks) score `76.6%–78.2%` at `$0.030–$0.036/trial`
  (`1.54M–1.98M` tokens/trial vs. Clippi's `1.05M`).

### Terminal-Bench 2.0

Evaluated with `openai/gpt-6.1-terra` (`effort=medium`) via Harbor:

- **Full 89-task sweep:** **72/89** (80.9%) / **72/85** (84.7% excluding 2
  provider safety blocks and 2 broken upstream verifier scripts), **0 timeouts**,
  **$3.42** total API cost (`88.1%` prompt cache hit rate).
- **Head-to-head vs. Codex CLI (20 identical TB2 tasks):**

| Metric | Clippi | Codex CLI | Delta |
| --- | ---: | ---: | ---: |
| Pass rate | **17 / 20** (85%) | 17 / 20 (85%) | tie |
| Input tokens (uncached) | **2.22M** (301k) | 10.29M (536k) | **4.6× fewer** (−44% uncached) |
| Output tokens | **48.3k** | 79.4k | **39% fewer** |
| Est. API cost | **$0.71** | $1.55 | **2.2× cheaper** |
| Container setup time | **34s** | 3,085s | **91× faster** |
| Total wall time | **2,650s** | 5,853s | **2.2× faster** |

See [Harness Design & Benchmarks](docs/FREEHAND.md) for architecture notes,
Freehand inspiration, and full benchmark breakdowns.

## Install

**Windows 10+** (PowerShell):

```powershell
irm https://raw.githubusercontent.com/rodrigonso/Clippi/main/tools/install/install.ps1 | iex
```

**macOS 15+ / Linux**:

```sh
curl -fsSL https://raw.githubusercontent.com/rodrigonso/Clippi/main/tools/install/install.sh | sh
```

Upgrade with `clippi upgrade`. Settings, credentials, and sessions live in
`~/.clippi`.

## Quick start

```sh
cd path/to/your/project
clippi --permission-mode ask          # /auth to sign in, /model to pick a model
clippi -p "explain the build system"  # single prompt
clippi --continue                     # resume latest session here
clippi --mode json -p "list TODOs"    # NDJSON event stream
```

## Building from source

Requires CMake 3.28+ and a C++23 toolchain (MSVC on Windows, Clang/GCC on
macOS/Linux; `libssl-dev` on Linux for CLI builds).

```powershell
.\tools\build.ps1 -Test      # Windows
```

```sh
bash tools/build.sh --test   # macOS / Linux
```

## Docs

- [Harness Design & Benchmarks](docs/FREEHAND.md) — architecture primitives, Freehand inspiration, Terminal-Bench 2.0 & 2.1 results
- [Usage](docs/USAGE.md) — CLI flags, tools, TUI shortcuts, slash commands, JSON mode
- [Configuration](docs/CONFIGURATION.md) — settings, providers, permissions, hooks, memory, skills
- [Architecture & Core SDK](docs/ARCHITECTURE.md) — layout, design, embedding `clippi_core`
- [Development & Releasing](docs/RELEASING.md) — build flags, packaging, CI, release checklist

## Safety & License

Clippi runs shell commands with your user permissions and sends context to the
selected provider. Start in `ask` mode to review actions. See
[SECURITY.md](SECURITY.md), [LICENSE](LICENSE) (MIT), and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
