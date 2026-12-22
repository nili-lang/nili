# Progress

CURRENT_PHASE: 4 — compiler quality and performance, Linux x86-64. Phases 1–3 have Linux verification; the cross-platform runtime gate is still open.  
CURRENT_TASK: NILI-141 — require a watchdog and a diagnostic on rejected inputs in the legacy byte-mutation driver.  
LAST_VERIFIED_TASK: NILI-132 — seeded grammar, parser rejection, formatter idempotence and O0/O3 output checked against an independent oracle.  
NEXT_TASK: Continue with NILI-141 on Linux, then NILI-131 (MCP version negotiation and typed argument validation). Native Windows NILI-122/123 and macOS process/thread runs remain deferred, not accepted.  
BASELINE_COMMIT: `9528ba6ec18856ac6c680243965a82e5071c2f96`; prior verified Linux runtime checkpoint `14cb0ef9f3`. Local commits: `8b7d6265b4` (startup capabilities), `26b54f2b47` (format diagnostics), `2b40ee6894` (benchmark runner), `d6ef832614` (CLI dispatch and AST test discovery), `9516f98126` (generated grammar). No push or release.  
MODIFIED_FILES: Capability analysis, formatter, CLI, native entry selection, test recipes/fixtures, benchmark harness, Fibonacci workloads and project records. The pre-existing user changes remain separate in the working tree; see `git status --short`.  
TESTS_PASSED: Latest `make all` and full `make test` passed on Linux x86-64, LLVM/LLD 23.1.7, including `using`/`defer`, field privacy, CLI/MCP, 200 mutations, six generated programs at O0/O3 and three bootstrap generations. Isolated CLI source archive rebuilt and passed CLI, capability, LSP, tools and benchmark checks. A second grammar seed, retained failure fixture, real watchdog timeout, and seven matched Fibonacci samples per language also passed.  
TESTS_FAILED: No outstanding Linux regression failures.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: Linux work is not blocked. An actual Windows and macOS host is still required for cross-platform acceptance.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/fuzz.sh build/nili`; `python3 tests/grammar.py build/nili --seed 23 --rounds 4`; `make test`.
