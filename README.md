<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/clippi-dark.png">
    <img src="docs/assets/clippi-light.png" alt="Clippi, a pixel-art paper clip with big eyes" width="110">
  </picture>
</p>

<h1 align="center">Clippi</h1>

<p align="center">A tiny, native C++23 coding agent for Windows, macOS, and Linux with a shell-first harness, OS sandboxing, and zero-runtime footprint.</p>

No C++ standard library, no JavaScript or Python runtime: a single native
binary that peaks at **16.7 MB RSS** (**3.2 MB** private memory) during a live
TLS + tool-calling session. Its minimal agent loop (a shell, editable working
context, and a per-turn usage meter) draws on
[*Freehand*](https://arxiv.org/abs/2612.02442) and pairs it with native OS
sandboxing, multiplexed persistent shells, four wire protocols, and first-class
Windows, macOS, and Linux support.

> [!NOTE]
> Public alpha: release builds are unsigned previews.

## Highlights

- **Single native binary:** ~1.5 MB executable with no runtime or companion
  daemons.
- **Minimal shell-first toolset:** `shell` (Git Bash on Windows with PowerShell
  fallback, `/bin/bash -lc` on macOS/Linux, model-controlled `timeout_ms` with a
  120s default), `persistent_shell` (cross-turn piped sessions), and `ask_user`,
  executed in parallel per turn.
- **Self-editable context & `[meter]`:** per-turn usage footer plus editable
  `context.json` so the model can prune history or attach images without
  breaking prompt caches when left untouched.
- **OS shell sandboxing:** Seatbelt on macOS, Landlock + `no_new_privs` on
  Linux, restricted tokens + hardened Job Objects on Windows
  (`--permission-mode yolo` bypasses).
- **Multi-provider, four wire protocols:** OpenAI, Anthropic, Gemini,
  OpenRouter, ChatGPT OAuth, Ollama, LM Studio, DeepSeek, DeepInfra, Groq, xAI,
  Mistral, Together, Fireworks, Cerebras, Perplexity, `models.dev` catalog sync,
  and custom endpoints, with OS keychain storage, secret scrubbing, and
  cross-wire thinking replay.
- **TUI, headless JSON, sessions & SDK:** full-screen TUI, `--mode json` NDJSON
  stream, branchable JSONL sessions, `AGENTS.md`, skills, hooks, per-repo
  `/dream` memory, and a dependency-free `clippi_core` SDK.

## Benchmarks

### Terminal-Bench 2.1

Evaluated on `v0.6.4` with `deepseek-ai/DeepSeek-V4.1-Flash` (`effort=high`,
DeepInfra) via Harbor across all 89 official tasks (`k=1`, **0** harness
crashes, **$1.84** total, **97.6%** prompt cache hit), shown alongside the
[HF Harness Leaderboard](https://huggingface.co/spaces/harness-hub/harness-leaderboard)
top 5 on the same model and effort (`k=3`, 87 tasks):

| Harness | Pass rate | Cost / trial | Cost / pass | Tokens / trial | Calls / trial | Agent time / trial |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Clippi `v0.6.4`** *(k=1, 89t)* | **84.3%** *(75/89)* | **$0.0207** | **$0.0246** | **1.05M** | **25.9** | **526.6s** |
| `copilot-cli` *(k=3, 87t)* | 78.2% *(68.0/87)* | $0.0298 | $0.0382 | 1.54M | 28.8 | 512.6s |
| `grok-build` *(k=3, 87t)* | 78.2% *(68.0/87)* | $0.0353 | $0.0452 | 1.80M | 33.6 | 626.2s |
| `kimi-code` *(k=3, 87t)* | 78.2% *(68.0/87)* | $0.0356 | $0.0455 | 1.98M | 29.4 | 549.9s |
| `openhands-sdk` *(k=3, 87t)* | 77.4% *(67.3/87)* | $0.0302 | $0.0390 | 1.60M | 31.1 | 526.1s |
| `cline` *(k=3, 87t)* | 76.6% *(66.7/87)* | $0.0313 | $0.0408 | 1.69M | 31.7 | 481.1s |

*Methodology note:* Clippi scored 75/89 overall (85.2% across 88 verified
trials) on a single `k=1` pass using local Docker + DeepInfra; HF rows average
3 attempts across 87 tasks on HF cloud infrastructure.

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
(Windows x86_64), **892 KB** (Linux x86_64). Verify peak RSS on any run with
`CLIPPI_PRINT_MEM=1`.

See [Harness Design & Benchmarks](docs/FREEHAND.md) for architecture notes and
full benchmark breakdowns.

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

- [Harness Design & Benchmarks](docs/FREEHAND.md): architecture primitives, Freehand inspiration, Terminal-Bench 2.0 & 2.1 results
- [Usage](docs/USAGE.md): CLI flags, tools, TUI shortcuts, slash commands, JSON mode
- [Configuration](docs/CONFIGURATION.md): settings, providers, permissions, hooks, memory, skills
- [Architecture & Core SDK](docs/ARCHITECTURE.md): layout, design, embedding `clippi_core`
- [Development & Releasing](docs/RELEASING.md): build flags, packaging, CI, release checklist

## Safety & License

Clippi runs shell commands with your user permissions and sends context to the
selected provider. Start in `ask` mode to review actions. See
[SECURITY.md](SECURITY.md), [LICENSE](LICENSE) (MIT), and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
