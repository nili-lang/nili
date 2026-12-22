# Progress

CURRENT_PHASE: 6 — native networking, Linux x86-64. Phases 1–5 have Linux verification; the cross-platform runtime gate remains open.  
CURRENT_TASK: Linux networking integration verified on local `fix/nili-159-linux-stack`; the main worktree remains untouched.  
LAST_VERIFIED_TASK: NILI-159 (compiler field privacy and `using`) and NILI-160 Linux acceptance (DNS, owned TCP/UDP, OpenSSL TLS, HTTP/1.1 and WebSocket).  
NEXT_TASK: Integrate this branch without discarding unrelated working-tree changes. Build the downstream web framework in a separate repository. NILI-180 and native macOS/Windows acceptance remain open.  
BASELINE_COMMIT: `59a795d` (native HTTP stack); `b46b9fe` adds only the verified compiler prerequisite from `15ac505`. No push or release.  
MODIFIED_FILES: Parser AST, parser, type storage, semantic analysis, lowering, Make test recipes, field/using tests and project records.  
TESTS_PASSED: Linux x86-64 `make all` and full `make test` on `fix/nili-159-linux-stack`, including TLS verification, HTTP/WebSocket, freestanding and three bootstrap generations. Clean `git archive b46b9fe` rebuilt and passed `fields.sh`, `using.sh`, `std_net.sh`, `std_tls.sh` and `std_http.sh`. Clean `git archive 15ac505` independently passed full `make test`.  
TESTS_FAILED: No outstanding failures on the Linux integration branch.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: Main has not absorbed the local integration branch. Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/linux_net.sh build/nili`; `sh tests/net_resolve.sh build/nili`; `sh tests/std_net.sh build/nili`; `make test`.
