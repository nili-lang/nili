# Progress

CURRENT_PHASE: Linux integration — ownership, networking, workspace LSP and offline artifact verification are integrated.  
CURRENT_TASK: NILI-159 clean-checkout landing.  
LAST_VERIFIED_TASK: Clean merged source passed NILI-159 (private fields and `using`), NILI-160 (DNS/TCP/UDP/TLS/HTTP/WebSocket), multi-file LSP and Linux artifact verification.  
NEXT_TASK: Continue the web framework in the separate **Akis** repository. Native Windows/macOS runs remain open.  
BASELINE_COMMIT: Linux networking branch `49a3a23` integrated alongside `5bd497f` (workspace LSP) and `b84bbcb` (offline release verifier). No push or release.  
MODIFIED_FILES: Capability analysis, formatter, CLI, native entry selection, MCP server, package cache/lock verification, stdlib (`std/text.nili`, `std/os.nili`, `std/net.nili`, `docs/stdlib.md`), Linux net runtime (`runtime/linux_net.nili`), fuzz diagnostic check, test recipes/fixtures, benchmark harness, Fibonacci workloads and project records. The pre-existing user changes remain separate in the working tree; see `git status --short`.  
TESTS_PASSED: Clean Linux x86-64 `make all`, `python3 tests/lsp.py build/nili`, and full `make test`, including fields, `using`, native sockets, TLS, HTTP/WebSocket, offline release verification, freestanding and bootstrap.  
TESTS_FAILED: No outstanding failures in the Linux integration run.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/linux_net.sh build/nili`; `sh tests/net_resolve.sh build/nili`; `sh tests/std_net.sh build/nili`; `make test`.
