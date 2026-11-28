# Development, CI, and Releasing

## Building and testing

Requires CMake 3.28+ and a C++23 toolchain (Visual Studio Desktop C++ workload
on Windows; Clang + Make/Ninja on macOS). Only Windows and macOS are supported.
Windows Release builds link `/MT` statically; Debug links `/MDd`. The CLI
fetches SHA256-pinned static libcurl 8.11.1 (`cmake/curl.cmake`, Schannel /
SecureTransport) and PCRE2 10.48 (`cmake/pcre2.cmake`).

```powershell
.\tools\build.ps1                                 # Release CLI -> build/clippi.exe
.\tools\build.ps1 -Config Debug                   # Debug CLI
.\tools\build.ps1 -Test                           # build + all offline suites
.\tools\build.ps1 -Test -TestArgs session,tools   # named suites
.\tools\build.ps1 -CoreOnly -Examples -Test       # dependency-free core SDK
.\tools\build.ps1 -BuildDir out\release -Test -Package   # relocatable ZIP + SHA256
```

```sh
MACOSX_DEPLOYMENT_TARGET=15.0 bash tools/build.sh --build-dir out/release --test --package
```

- Pass `-CurlArchive` / `-Pcre2Archive` (`--curl-archive` / `--pcre2-archive`)
  for offline builds; hashes are verified on every configure.
- `-Clean` / `--clean` rebuilds without removing `_deps/`. Use distinct build
  directories across platforms/compilers (`-CoreOnly` defaults to `out/core`).
- `clippi_tests` flags: `--list`, `<suite...>`, `--filter <substr>`, `--all`
  (includes `network`-tagged suites like `http_live`), `--benchmark`.
- Register new tests as `tests/test_*.cpp` + one row in `tests/suites.txt`
  (`core` or `cli`).

## Packaging and install scripts

`-Package` / `--package` creates a runtime-only archive (`ZIP` on Windows,
`TGZ` on macOS) + SHA256 sidecar under `<build-dir>/packages/`, bundling
`LICENSE`, `THIRD_PARTY_NOTICES.md`, `licenses/`, and
`share/clippi/DISTRIBUTION.txt`. Packaging rejects Debug builds, missing
notices, and non-system runtime DLLs (including VC runtime DLLs).

`tools/install/install.ps1` and `install.sh` resolve the newest non-draft
release via `GET /repos/{owner}/{repo}/releases?per_page=1` and download assets
from `releases/download/vX.Y.Z/`. Archive and checksum filenames are therefore
a public contract, and **publishing a draft immediately serves it to new
installs and `clippi upgrade`**.

## Native CI

[`.github/workflows/native.yml`](../.github/workflows/native.yml) builds and
tests both the core SDK (with example) and CLI on three native runners
(`windows-2025-vs2026`, `macos-15`, `macos-15-intel` with
`MACOSX_DEPLOYMENT_TARGET=15.0`), using commit-pinned GitHub Actions:

- `actions/checkout` v7.0.1 (`3d3c42e5aac5ba805825da76410c181273ba90b1`)
- `actions/upload-artifact` v7.0.1 (`043fb46d1a93c77aae656e7c1c64a875d1fc6a0a`)
- `actions/download-artifact` v8.0.1 (`3e5f45b2cfb9172054b4087a40e8e0b5a5461e7c`)
- `actions/github-script` v9.0.0 (`3a2844b7e9c422d3c10d287c895573f7108da1b3`)

Each job extracts its package outside the checkout, runs `--help`/`--version`
with an isolated profile/PATH, exercises the platform install script via
`CLIPPI_INSTALL_ARCHIVE` (fresh install + no-op rerun), and audits contents and
notices via `tools/ci/package.cjs`. Build jobs hold `contents: read`; only a
`v<VERSION>` tag push runs the draft-release job (`contents: write`), creating
or updating a **draft prerelease only** and refusing published releases.

Validate CI helpers locally (no npm dependencies):

```powershell
node --test tools\ci\ci.test.cjs
```

## Public-alpha release checklist

Keep `VERSION` (`X.Y.Z`) and the git tag (`vX.Y.Z`) in sync. Preview status is
a GitHub prerelease flag, not a `VERSION` suffix.

Before publishing a draft manually:
1. Confirm attribution, `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `licenses/`.
2. Audit the working tree and git history for private config, credentials, or
   session logs before making commits public.
3. Require green native CI on all three targets (Windows x64, macOS arm64/x64)
   and manually exercise TUI, first-run auth, project trust, Ask-mode
   approval/cancel, file tools, shell output, session resume, and HTTPS on
   target OS versions (Windows 10+ including a non-ASCII path; macOS 15+).
4. Decide whether unsigned previews are acceptable or complete code signing /
   notarization first. Do not advise disabling OS security protections.
5. Verify draft filenames, checksums, notices, version, and release notes, then
   publish and confirm README install commands match the live assets.
