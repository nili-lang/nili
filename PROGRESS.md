# Progress

CURRENT_PHASE: 5 — tooling and standard library, Linux x86-64. Phases 1–5 have Linux verification; the cross-platform runtime gate remains open.  
CURRENT_TASK: Next unblocked Linux task: NILI-160 (native networking) or NILI-180 (multi-file LSP overlays).  
LAST_VERIFIED_TASK: NILI-151 — standard library and runtime API boundaries (`docs/stdlib.md`, `std.text` UTF-8/hex/lines, `std.os` env/temp/paths/remove_file).  
NEXT_TASK: Plan and implement NILI-160 (Linux native TCP/UDP/DNS lifecycle) or NILI-180 (shared multi-file LSP overlays). Native Windows NILI-122/123 and macOS runs remain deferred, not accepted.  
BASELINE_COMMIT: `9528ba6ec18856ac6c680243965a82e5071c2f96`; prior verified Linux runtime checkpoint `14cb0ef9f3`. Local commits: `8b7d6265b4` (startup capabilities), `26b54f2b47` (format diagnostics), `2b40ee6894` (benchmark runner), `d6ef832614` (CLI dispatch and AST test discovery), `9516f98126` (generated grammar), `2d8e40c` (mutation watchdog and diagnostics), `3315712` (MCP version negotiation and argument validation), `c4bd9f4` (package identity cache and offline lock verification), `a251d39` (stdlib API boundaries). No push or release.  
MODIFIED_FILES: Capability analysis, formatter, CLI, native entry selection, MCP server, package cache/lock verification, stdlib (`std/text.nili`, `std/os.nili`, `docs/stdlib.md`), fuzz diagnostic check, test recipes/fixtures, benchmark harness, Fibonacci workloads and project records. The pre-existing user changes remain separate in the working tree; see `git status --short`.  
TESTS_PASSED: Latest `make all` and full `make test` passed on Linux x86-64, LLVM/LLD 23.1.7, including `tests/run/stdlib_boundaries.nili`, `tests/mcp.py`, `tests/pkg_identity.sh`, `tests/tools.sh`, 200 mutations + `fuzz_watchdog.sh` (recognizing loader diagnostics), six generated grammar programs at O0/O3, freestanding and three bootstrap generations. Isolated `git archive` builds passed for `3315712` (`mcp.py`, `tools.sh`), `c4bd9f4` (`pkg_identity.sh`, `tools.sh`), and `a251d39` (`run.sh`, `tools.sh`, `fuzz.sh`).  
TESTS_FAILED: No outstanding Linux regression failures.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: Linux work is not blocked. An actual Windows and macOS host is still required for cross-platform acceptance.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/run.sh build/nili`; `sh tests/pkg_identity.sh build/nili`; `python3 tests/mcp.py build/nili`; `make test`.
