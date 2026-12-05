<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/clippi-dark.png">
    <img src="docs/assets/clippi-light.png" alt="Clippi, a pixel-art paper clip with big eyes" width="110">
  </picture>
</p>

<h1 align="center">Clippi</h1>

<p align="center">A tiny, native C++23 coding agent for Windows, macOS, and Linux.</p>

Zero C++ standard library, zero JavaScript runtime. A live run with TLS and
streaming peaks around **12 MB RSS**.

> [!NOTE]
> Public alpha: release builds are unsigned previews.

## Highlights

- **Single native binary** — no runtime, package manager, or helper tools.
- **Freehand toolset** — `shell` (PowerShell on Windows, `/bin/bash -lc` on
  macOS/Linux), `persistent_shell` (long-lived piped sessions), and `ask_user`,
  executed in parallel per turn.
- **Self-editable context** — per-turn `[meter]` footer plus an editable
  `context.json` for pruning turns or attaching images on demand.
- **OS shell sandboxing** — Seatbelt (`sandbox-exec`) on macOS, restricted
  tokens + hardened Job Objects on Windows, Landlock + `no_new_privs` on Linux
  (`--permission-mode yolo` bypasses).
- **Providers** — OpenRouter, OpenAI, and ChatGPT via OpenAI's Responses API.
- **Durable sessions** — branchable JSONL logs with resume and fork.
- **Full-screen TUI & headless JSON mode** — plus `AGENTS.md`, Agent Skills,
  prompt templates, lifecycle hooks, and plain-Markdown per-repo memory (`/dream`).
- **Dependency-free core SDK** (`clippi_core`).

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

- [Usage](docs/USAGE.md) — CLI flags, tools, TUI shortcuts, slash commands, JSON mode
- [Configuration](docs/CONFIGURATION.md) — settings, providers, permissions, hooks, memory, skills
- [Architecture & Core SDK](docs/ARCHITECTURE.md) — layout, design, embedding `clippi_core`
- [Development & Releasing](docs/RELEASING.md) — build flags, packaging, CI, release checklist

## Safety & License

Clippi runs shell commands with your user permissions and sends context to the
selected provider. Start in `ask` mode to review actions. See
[SECURITY.md](SECURITY.md), [LICENSE](LICENSE) (MIT), and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
