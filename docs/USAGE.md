# Usage

## Command line

```sh
clippi                                      # full-screen TUI
clippi -p "summarize README.md"             # one prompt, then exit
clippi -m z-ai/glm-4.6 -p "explain main"    # override model for this run
clippi --permission-mode ask -p "review"    # ask | auto | yolo
clippi --mode json -p "list TODOs"          # NDJSON event stream (requires -p)
clippi --continue                           # resume latest session in this project
clippi --resume SESSION_ID                  # resume exact session ID (any project)
clippi --no-session                         # in-memory only, no session writes
clippi --system-prompt SYSTEM.md            # replace system prompt (file or text)
clippi --append-system-prompt "Be terse"    # append to system prompt (repeatable)
clippi --no-context-files                   # skip AGENTS.md / CLAUDE.md discovery
clippi --no-skills                          # skip SKILL.md discovery
clippi --skill ./my-skill                   # load one skill explicitly (repeatable)
clippi --no-prompt-templates                # skip prompt-template discovery
clippi --prompt-template ./review.md        # load one template (repeatable)
clippi -t read,ls,grep                      # allowlist tools
clippi -xt shell,write                      # exclude tools (applied after -t)
clippi --no-tools                           # disable all tools (-nt wins over -t/-xt)
clippi --max-turns 25                       # ask to continue every N turns (0: unlimited)
clippi --approve / --no-approve             # override project trust for this run
clippi --no-memory                          # disable memory wiki for this run
clippi --dream                              # consolidate this repository's memory wiki
clippi --logout openrouter                  # remove stored provider credentials
clippi upgrade                              # update to the latest release
```

Set `CLIPPI_PRINT_MEM=1` to print peak RSS at exit. Interactive mode may start
without credentials and prompts `/auth`; `-p` fails fast.

## Tools

Built-in tools enabled by default: `read`, `write`, `edit`, `ls`, `find`,
`grep`, `shell`, and `ask_user`, plus `remember` when the memory wiki is on at
startup. Disabling a tool removes its snippet and guidelines from the system
prompt; unknown tool names are errors.

- **`read` / `shell` limits:** Text results keep at most **2,000 lines and
  50 KiB** (`read` keeps the head, `shell` keeps the tail) using bounded
  streaming buffers. Overflowing `shell` output spills to
  `shell-<hex>.log` in the session artifact directory (or OS temp under
  `--no-session`), with its path returned in the result. Shell commands have no
  default timeout. `read` accepts raw images up to **10 MiB** (base64-encoded).
- **`grep` / `find`:** In-process PCRE2 search with no external binaries.
  Streams UTF-8 / BOM UTF-16 through a reusable buffer, skips NUL binaries,
  rejects lines > 8 MiB and regex callouts/`\C`, caps results at 100 matches /
  50 KiB / 500 chars per line, respects `.gitignore` and `.ignore` (including
  parents; excludes global git excludes), and does not recurse into symlinks.
- **`ask_user`:** Lets the agent ask a free-form or multiple-choice question
  mid-run (always runs alone; choice lists include `Other (type your own
  answer)`). Returns an error when non-interactive (`-p`, `--mode json`).

## Interactive TUI

On a TTY without `-p`, Clippi launches a full-screen alternate-screen TUI
(markdown transcript, sticky cwd/git-branch line, status bar with model/effort,
context-window usage bar, and multi-line editor). It paints the first frame
synchronously before HTTP/context warmup and falls back to plain streaming text
when stdin/stdout is not a TTY. Honors `NO_COLOR`.

### Shortcuts

| Key / Mouse | Action |
| --- | --- |
| `Enter` | Send prompt (or steer mid-turn as `↳ steer`) |
| `Shift+Enter` / `Ctrl+J` / `Alt+Enter` | Insert newline (`Shift+Enter` requires kitty protocol or `modifyOtherKeys`; `Ctrl+J` / `Alt+Enter` work everywhere) |
| `↑` / `↓`, `Ctrl+←/→`, `Home` / `End` | Move cursor; `↑`/`↓` at edges recall history; `Shift` + move selects |
| `Ctrl+W` / `Ctrl+U` / `Ctrl+K` | Delete word / to line start / to line end |
| `Shift+Tab` | Cycle permission mode (`ask → auto → yolo → ask`) |
| `Ctrl+C` | Copy selection (OSC 52), or interrupt turn / cancel / clear / quit |
| `Esc` × 2 (within 500 ms) | Clear idle composer or interrupt active turn |
| `Ctrl+O` | Expand all collapsed tools, or collapse all |
| `Ctrl+L` / `Ctrl+D` | Repaint / quit |
| Mouse wheel / drag / click | Scroll, select text, drag scrollbar, click turn header to collapse/expand |

Tool calls start collapsed on one row (action, target, outcome, live spinner).
Running `shell` calls show their last two preview lines; failures show up to
two diagnostic lines automatically.

### Slash commands

Type `/` to open the searchable command flyout (`Tab` completes, `Enter` runs,
`Esc` dismisses). During an active turn, only `/debug`, `/exit`, and `/clear`
act immediately.

- `/auth` — sign in to OpenRouter or ChatGPT in the browser, then pick a model.
- `/model` — pick a model (live catalog or manual ID), effort, and context tier.
- `/permissions [ask|auto|yolo|reset]` — change mode or open TUI settings;
  `/permissions model [<id>|default]` configures the Auto reviewer model.
- `/session`, `/name [title|--clear]`, `/sessions [all]`, `/resume [id]` —
  inspect, rename, browse, or switch durable sessions (cross-project resume
  switches cwd and re-evaluates trust).
- `/tree`, `/checkout <entry-id>`, `/fork [entry-id]` — navigate or fork branches.
- `/compact [instructions]` — durably summarize the active branch.
- `/memory [lint|on|off|restore]`, `/dream [watch]` — manage the
  [memory wiki](CONFIGURATION.md#memory-wiki-and-dreaming).
- `/skill:<name>` and `/<template>` — invoke
  [skills and prompt templates](CONFIGURATION.md#skills-and-prompt-templates).
- `/trust`, `/reload` — save project trust (takes effect on restart) or reload
  settings/prompts while idle.
- `/debug [on|off]` — toggle the TUI FPS / TTFT / token-rate / RSS overlay
  (starts off, never saved).
- `/rounded [on|off]` — toggle rounded vs square borders/bullets (saved to
  `settings.json`).
- `/clear`, `/exit` (`/quit`) — start a fresh session or exit.

Sessions live in `~/.clippi/sessions/v2/<project-key>/<session-id>.jsonl`, with
a live `<session-id>.lock` sentinel while open and `<session-id>/` for overflow
artifacts.

## JSON mode

`--mode json` (requires `-p`) emits one flushed JSON object per line on stdout
synchronously from the harness (never coalesced or dropped), keeping diagnostics
on stderr:

```json
{"type":"agent_start","turn":"run"}
{"type":"record","kind":"message","record":{...}}
{"type":"turn_start","turn":"run"}
{"type":"text_delta","index":0,"text":"pong"}
{"type":"turn_end","turn":"run","outcome":"succeeded"}
{"type":"agent_end","turn":"run","outcome":"succeeded"}
{"type":"result","ok":true}
```

Event types: `agent_start`, `agent_end`, `turn_start`, `turn_end`,
`text_delta`, `thinking_delta`, `tool_call_delta`, `tool_start`, `tool_update`,
`tool_end`, `retry_start`, `retry_end`, `permission_review_start`,
`permission_review_end`, `queue_update`, `cancel_requested`, `record` (verbatim
session entry), and final `result` (`ok` matches exit code; adds `error` on
failure or `message` on early stop such as turn limit).
