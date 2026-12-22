# Progress

CURRENT_PHASE: 8 — multi-file LSP overlays verified on Linux x86-64; next NILI-190 / separate-repo Web Framework / Nilimap.  
CURRENT_TASK: Running full Linux regression after NILI-180 (multi-file unsaved LSP overlays + UTF-16 `positionEncoding`).  
LAST_VERIFIED_TASK: NILI-160 (`std.net`, `std.tls`, native `std.http`/WebSocket) + NILI-180 (LSP multi-file overlays & UTF-16).  
NEXT_TASK: Land NILI-159 compiler prerequisites for a clean checkout, check NILI-190 release verification, then build the separate-repo Web Framework and Nilimap. Native Windows NILI-122/123 and macOS runs remain deferred.  
BASELINE_COMMIT: `9528ba6ec18856ac6c680243965a82e5071c2f96`; Linux Phase 5 checkpoint `edf01a9`. Networking commits: `3a21868` (socket ABI), `13930f0` (peer and address reuse), `aa10620` (DNS API), `3b45309` (peer/reuse assertions), `60f4dd3` (public owned sockets; requires worktree prerequisites). No push or release.  
MODIFIED_FILES: Capability analysis, formatter, CLI, native entry selection, MCP server, package cache/lock verification, stdlib (`std/text.nili`, `std/os.nili`, `std/net.nili`, `docs/stdlib.md`), Linux net runtime (`runtime/linux_net.nili`), fuzz diagnostic check, test recipes/fixtures, benchmark harness, Fibonacci workloads and project records. The pre-existing user changes remain separate in the working tree; see `git status --short`.  
TESTS_PASSED: Integrated Linux x86-64 `make all` and full `make test`, including `std_net.sh`, freestanding and three bootstrap generations. In a temporary archive of `60f4dd3`, overlaying `src/parser/{ast,parser}.nili`, `src/sema/{sema,type}.nili`, `src/ir/lower.nili`, and the field/using test scripts sufficed for the Linux field, using/defer, runtime socket, resolver and public socket tests.  
TESTS_FAILED: Clean archive `60f4dd3` builds both compiler stages and passes raw socket tests, but importing `std.net` rejects `private` fields. The integrated Linux worktree passed full `make test`, including `std_net.sh`.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: The public socket commit needs the recovered compiler changes for a clean checkout. Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/linux_net.sh build/nili`; `sh tests/net_resolve.sh build/nili`; `sh tests/std_net.sh build/nili`; `make test`.
