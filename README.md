<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/clippi-dark.png">
    <img src="docs/assets/clippi-light.png" alt="Clippi, a pixel-art paper clip with big eyes" width="110">
  </picture>
</p>

<h1 align="center">Clippi</h1>

<p align="center">A tiny, native coding agent for Windows and macOS.</p>

Clippi is a C++23 reimplementation of the core of
[pi](https://github.com/earendil-works/pi) with no JavaScript runtime. A
complete live run, including TLS and a streamed model response, peaks at about
**12 MB of memory**. An empty Node.js process uses about 33 MB before it loads
an agent at all.

> [!NOTE]
> Clippi is in public alpha. Release builds are unsigned previews, so Windows
> SmartScreen or macOS Gatekeeper may warn on first launch.

## Features

- **Small and self-contained.** One static executable with no runtime, package
  manager, or helper tools to install.
- **Full-screen terminal UI** with markdown rendering, a multi-line editor,
  mid-turn steering, and a plain mode for pipes and scripts.
- **Minimal Freehand toolset:** `shell` (PowerShell on Windows, `/bin/bash -lc`
  on macOS) and `ask_user`, keeping the system prompt tiny and letting the model
  compose native OS commands directly. Tool calls in a turn run in parallel.
- **Self-editable context & live meter:** every turn appends a `[meter]` token
  and elapsed-time footer, and materializes an editable `context.json` so the
  agent can prune old turns or attach images on demand.
- **OS-level shell sandboxing:** macOS `sandbox-exec` (Seatbelt) profiles scoped
  to writable roots and credential deny-lists; hardened Windows Job Objects and
  restricted tokens (`--permission-mode yolo` runs unsandboxed).
- **OpenRouter and ChatGPT.** Sign in through the browser or use an API key,
  then pick any model from the provider's live catalog.
- **Durable, branchable sessions** with resume and fork.
- **Permission modes:** Ask before every change, Auto-approve routine actions,
  or Yolo. External hooks can veto any tool call.
- **Project context:** `AGENTS.md` / `CLAUDE.md`, [Agent Skills](https://agentskills.io),
  and prompt templates.
- **Cross-session memory:** plain Markdown notes per repository with `INDEX.md`
  (up to 4 KB) loaded at session start and consolidated on demand with `/dream`.
- **Embeddable core SDK** with no third-party dependencies.

## Install

**Windows 10+** (PowerShell):

```powershell
irm https://raw.githubusercontent.com/rodrigonso/Clippi/main/tools/install/install.ps1 | iex
```

**macOS 15+** (Terminal):

```sh
curl -fsSL https://raw.githubusercontent.com/rodrigonso/Clippi/main/tools/install/install.sh | sh
```

The installer downloads the latest release, verifies its SHA-256 checksum, and
puts `clippi` on your `PATH`. No administrator rights are needed. Set
`CLIPPI_INSTALL_VERSION=X.Y.Z` to install a specific release, or
`CLIPPI_INSTALL_DIR` to choose the location. If no release is published yet,
[build from source](#building-from-source).

Upgrade with `clippi upgrade`. To uninstall, delete
`%LOCALAPPDATA%\Programs\clippi` on Windows (and remove its `bin` folder from
your user `PATH`), or `~/.local/share/clippi` and `~/.local/bin/clippi` on
macOS. Settings, credentials, and sessions live in `~/.clippi`.

## Quick start

```sh
cd path/to/your/project
clippi --permission-mode ask
```

Run `/auth` to sign in to OpenRouter or ChatGPT (or set `OPENROUTER_API_KEY`),
then choose a model with `/model`. Type `/` to see every command.

```sh
clippi -p "explain the build system"             # one prompt, then exit
clippi --continue                                # resume the last session here
clippi --mode json -p "list the TODOs" > out.jsonl   # NDJSON event stream
clippi -t shell                                  # shell-only tool set
clippi --help                                    # all options
```

## Configuration

| Path | Purpose |
|---|---|
| `~/.clippi/settings.json` | Provider, model, permissions, retries |
| `~/.clippi/auth.json` | Stored credentials |
| `~/.clippi/hooks.json` | [Lifecycle hooks](docs/CONFIGURATION.md#lifecycle-hooks) |
| `AGENTS.md`, `CLAUDE.md` | Project instructions, global and per directory |
| `.agents/skills/`, `~/.clippi/skills/` | [Skills](docs/CONFIGURATION.md#skills-and-prompt-templates) |
| `~/.clippi/prompts/` | [Prompt templates](docs/CONFIGURATION.md#skills-and-prompt-templates) |

## Documentation

- [Usage](docs/USAGE.md): command line, tools, TUI, slash commands, JSON mode
- [Configuration](docs/CONFIGURATION.md): prompts, project trust, providers,
  authentication, permissions, hooks, memory wiki, skills, and templates
- [Architecture & Core SDK](docs/ARCHITECTURE.md): layout, TUI/markdown design,
  and embedding `clippi_core`
- [Development, CI & Releasing](docs/RELEASING.md): building, testing,
  packaging, native CI, and release checklist

## Building from source

Requires CMake 3.28+ and a C++23 toolchain: Visual Studio with the Desktop
development with C++ workload on Windows, or Clang with Make or Ninja on macOS.

```powershell
.\tools\build.ps1 -Test      # Windows: build and run the offline test suite
```

```sh
bash tools/build.sh --test   # macOS
```

The executable is written to `build/`. See [Development & Releasing](docs/RELEASING.md)
for build options, the dependency-free core SDK, and packaging.

## Safety

Clippi reads and modifies files and runs shell commands with your user's
permissions, and sends conversation and tool context to the selected model
provider. Permission modes are an approval policy, not a sandbox. Start in Ask
mode and review what the agent proposes. To report a vulnerability, see the
[security policy](SECURITY.md).

## License

[MIT](LICENSE). Upstream material retains its own license; see
[third-party notices](THIRD_PARTY_NOTICES.md).
