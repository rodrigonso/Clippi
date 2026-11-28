# Configuration

## Settings and files

Settings are written atomically to `~/.clippi/settings.json`. Key fields:

```json
{
  "defaultProjectTrust": "ask",
  "permissionReviewerModels": {
    "openrouter": "openai/gpt-6-luna",
    "openai-codex": "gpt-6-luna"
  },
  "compaction": { "enabled": true, "reserveTokens": 16384, "keepRecentTokens": 20000 },
  "cacheIdleMinutes": 10,
  "retry": { "enabled": true, "maxRetries": 3, "baseDelayMs": 2000, "maxDelayMs": 8000 },
  "turnLimit": { "enabled": true, "maxTurns": 100 },
  "memory": true,
  "dreamModel": "",
  "rounded": true
}
```

| Path | Purpose |
| --- | --- |
| `~/.clippi/settings.json` | Provider, model, effort, trust default, permissions, compaction, retries, memory, UI style |
| `~/.clippi/auth.json` | Credentials (atomic writes, restricted perms) |
| `~/.clippi/trust.json` | Saved hierarchical project trust decisions (nearest ancestor wins) |
| `~/.clippi/hooks.json` | External lifecycle hooks (separate so settings rewrites never drop them) |
| `~/.clippi/models/<provider>.json` | Cached live model catalog (context windows, effort tiers) |
| `~/.clippi/sessions/v2/<project-key>/` | Durable JSONL sessions, `.lock` sentinels, artifact dirs |

## Project context, prompts, and trust

Clippi loads the first regular file named `AGENTS.override.md`, `AGENTS.md`,
`AGENTS.MD`, `CLAUDE.md`, or `CLAUDE.MD` from `~/.clippi` and each directory
from filesystem root through cwd (disable with `--no-context-files` / `-nc`).

System prompt overrides (highest precedence last):
1. Built-in prompt (or `~/.clippi/SYSTEM.md` / `~/.clippi/APPEND_SYSTEM.md`)
2. Trusted project `<cwd>/.clippi/SYSTEM.md` / `APPEND_SYSTEM.md`
3. `--system-prompt` / repeatable `--append-system-prompt` (read as file if it
   exists, else literal text)

Project prompt overrides, project skills, and project templates require trust
(`defaultProjectTrust`: `ask` | `always` | `never`; one-run override `--approve`
/ `--no-approve`). `/trust` saves a decision for the next launch; `/reload`
reloads settings and prompts under the current process trust (failing closed if
new gated files appear without an active trust override).

## Providers and authentication

Both providers use OpenAI's Responses API (`POST <base>/responses`, `store: false`,
`include: ["reasoning.encrypted_content"]`) through one client:

| Provider | Default base URL | API key env | Base URL env | Default model |
| --- | --- | --- | --- | --- |
| `openrouter` | `https://openrouter.ai/api/v1` | `OPENROUTER_API_KEY` | `OPENROUTER_BASE_URL` | `openrouter/auto` |
| `openai-codex` | `https://chatgpt.com/backend-api` | — (sign-in only) | `OPENAI_CODEX_BASE_URL` | `gpt-6.1-sol` |

- **OpenRouter:** `/auth` runs OAuth PKCE via a one-shot `127.0.0.1` listener
  (or code paste under SSH) and stores an API key labeled `Clippi`. Resolution
  order: stored `api_key` → `OPENROUTER_API_KEY`.
- **ChatGPT:** `/auth` runs OAuth PKCE against `auth.openai.com` returning to
  `http://localhost:1455/auth/callback` (or redirect-URL paste). Access tokens
  auto-refresh with a lock beside `auth.json` (refresh tokens are single-use).
  Usage counts against your ChatGPT plan per OpenAI's terms.
- **Model catalogs:** `/model` queries the live catalog and caches metadata in
  `~/.clippi/models/<provider>.json` (no compiled model table). Reasoning replay
  is model-scoped; switching models mid-session drops prior encrypted reasoning.
- `--logout <provider>` removes stored credentials.

## Compaction, retries, and turn limit

- **Auto-compaction:** Before each request, if context tokens (from provider
  usage or byte estimate) exceed `contextWindow - reserveTokens`, Clippi folds
  older turns into one summary while keeping `keepRecentTokens` verbatim
  starting at a user turn (preserving tool call/result pairing). Summaries carry
  cumulative `<read-files>` and `<modified-files>` lists from `read`/`write`/`edit`.
  `/compact [instructions]` folds the whole branch on demand.
- **Idle compaction:** In the TUI, after `cacheIdleMinutes` (default `10`,
  `0` to disable) of inactivity after a prompt, Clippi compacts past
  `keepRecentTokens` and (with memory on) launches a background dream.
- **Retries:** Enabled by default (`maxRetries: 3`, `2s → 4s → 8s` backoff,
  no jitter). Transport does not retry independently.
- **Turn limit:** Stops after `maxTurns` (default `100`, `0` for unlimited)
  unattended tool turns and asks to continue (stops cleanly in headless mode).
  User steering resets the counter.

## Permissions

Select mode via `--permission-mode`, `/permissions`, or `Shift+Tab` in the TUI:

- **Ask:** Allows inspection tools; prompts before writes, edits, shell, and
  unknown tools.
- **Auto** *(default)*: Also admits workspace-local writes/edits (excluding
  `.git`, `.clippi`, `.agents`) and a narrow reversible shell allowlist. Other
  bounded actions go to a cheap **reviewer** model on the active provider
  (default `openai/gpt-6-luna` on OpenRouter, `gpt-6-luna` on ChatGPT;
  configure via `/permissions model [<id>|default]` or `permissionReviewerModels`).
  The reviewer sees only the tool name, exact action, and recent user text —
  never tool output — and must call `permission_decision(allow|ask)`. Anything
  ambiguous, oversized (> 2,048 bytes), outside-workspace file content, errored,
  or cancelled **fails closed** to human approval (via `ask_user` with an opaque
  request ID), or denies in headless mode. *Model judgment is not a sandbox or
  calibrated safety guarantee.*
- **Yolo:** Bypasses built-in prompts and reviewer, but not `PreToolUse` hooks.

`Always for this session` grants live only in memory; `/permissions reset`
clears them and restores Ask.

## Lifecycle hooks

Configured in `~/.clippi/hooks.json`:

```json
{
  "hooks": {
    "SessionStart": [{ "hooks": [{ "type": "command", "command": "notify.exe", "timeout": 10 }] }],
    "PreToolUse": [{ "matcher": "read|write", "hooks": [{ "type": "command", "command": "audit.exe" }] }]
  }
}
```

- **Events:** `SessionStart`, `UserPromptSubmit`, `PreToolUse`, `PostToolUse`,
  `Stop`, `StopFailure`, `SessionEnd`. `matcher` is a `|`-separated exact tool
  name list (or `*`/empty) for tool events only. `timeout` defaults to 10s.
- **Payload (stdin JSON):** `hook_event_name`, `session_id`, `cwd`,
  `transcript_path`, plus `tool_name`, `tool_call_id`, `tool_input` (omitted
  with `"tool_input_omitted": true` if > 16 KiB), and `interactive` (`PreToolUse`
  only). Commands run via the platform shell (`cmd.exe` on Windows — prefix
  local scripts with `.\`).
- **Reporting events** (all except `PreToolUse`) run asynchronously on a worker
  thread in event order, ignore output/exit codes, and are skipped under
  `--no-session`. `SessionEnd` runs synchronously on exit.
- **`PreToolUse` gate** runs synchronously on the agent thread before any tool
  in a batch starts (active even under `--no-session`), independent of built-in
  permissions, first block wins, and **fails closed** on spawn/timeout/cancel/
  > 64 KiB stdout errors. A JSON stdout object with boolean `block`
  (`{"block": true, "reason": "...", "terminate": true}`) outranks the exit
  code (`0` allows, non-zero blocks with stdout as reason; stderr is discarded).

## Memory wiki and dreaming

Each repository shares a wiki keyed by its git common directory (shared across
worktrees; non-git directories get their own):

```text
~/.clippi/memory/<repo-key>/
  pages/<slug>.md   # Obsidian-compatible pages with [[slug]] links
  journal.jsonl     # append-only log written by Clippi (write/edit refused)
  .dream/           # state, progress, inbox digests, snapshots (last 3), lock
```

Page header: `title`, `type` (`user|feedback|project|reference|topic`),
`summary` (< 160 B), `pinned` (`true|false`). When `read` is enabled, startup
and `/reload` inject a `<memory_wiki>` block (pinned bodies up to 4 KiB +
generated catalog up to 200 lines / 25 KiB). `pages/` is an allowed writable
root; saved pages are auto-linted. With memory on at startup, the `remember`
tool records short notes (≤ 2,000 B) in `journal.jsonl` for the next dream.
Disable with `"memory": false`, `--no-memory`, or `CLIPPI_NO_MEMORY=1`.

**Dreaming** runs offline (automatically after `cacheIdleMinutes`, via `/dream`,
`/dream watch`, or `clippi --dream`): locks `.dream/lock`, digests new session
transcripts into `.dream/inbox/`, snapshots `pages/`, runs a headless agent
confined to writing `pages/`, lints (up to 2 follow-up turns), and advances
`.dream/state.json` on success. Customize its prompt via `~/.clippi/DREAM.md`
or trusted `<repo>/.clippi/DREAM.md` (`{{inbox}}`, `{{pages}}`, `{{repo}}`,
`{{page_limit}}`, `{{pinned_limit}}`). `/memory restore` rolls back to the
latest snapshot.

## Skills and prompt templates

- **Skills ([Agent Skills](https://agentskills.io/specification)):** `SKILL.md`
  files with `name` and required `description` frontmatter (`disable-model-invocation: true`
  hides from system prompt). Discovered in order (**first name wins**, matching
  pi): `~/.clippi/skills/`, `~/.agents/skills/`, `.agents/skills/` (repo root to
  cwd, trusted), `<cwd>/.clippi/skills/` (trusted), `settings.json` `skills`,
  `--skill <path>`. When `read` is enabled, metadata enters `<available_skills>`;
  run `/skill:<name> [instructions]` to invoke directly.
- **Prompt templates:** Non-recursive `.md` files becoming `/<filename>` slash
  commands (never enter the system prompt). Discovered in order (first wins):
  `~/.clippi/prompts/`, `<cwd>/.clippi/prompts/` (trusted), `settings.json`
  `promptTemplates`, `--prompt-template <path>`. Optional `description` and
  `argument-hint` frontmatter. Built-in commands cannot be shadowed.
  Placeholders: `$1`, `$2`, `$ARGUMENTS`/`$@`, `${1:-default}`,
  `${ARGUMENTS:-default}`, `${@:2}`, `${@:2:3}` (`${1}` without a default is
  literal).
