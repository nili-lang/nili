# Progress

CURRENT_PHASE: 9 — offline release verifier complete on Linux x86-64; moving to separate-repo Web Framework (Akis) and Nilimap.  
CURRENT_TASK: Completed NILI-190 (`scripts/verify_release.py` + `tests/release_verify.sh`).  
LAST_VERIFIED_TASK: NILI-160 (`std.net`, `std.tls`, native `std.http`/WebSocket), NILI-180 (multi-file LSP overlays & UTF-16), NILI-190 (offline release verification).  
NEXT_TASK: Build separate-repo Web Framework **Akis** (`/home/ibrahim/opensource/akis`), then **Nilimap** (`/home/ibrahim/opensource/Nilimap`). NILI-159 clean-checkout landing and native Windows/macOS runs remain separate.  
BASELINE_COMMIT: `9528ba6ec18856ac6c680243965a82e5071c2f96`; Linux Phase 5 checkpoint `edf01a9`. Networking commits: `3a21868` (socket ABI), `13930f0` (peer and address reuse), `aa10620` (DNS API), `3b45309` (peer/reuse assertions), `60f4dd3` (public owned sockets; requires worktree prerequisites). No push or release.  
MODIFIED_FILES: Capability analysis, formatter, CLI, native entry selection, MCP server, package cache/lock verification, stdlib (`std/text.nili`, `std/os.nili`, `std/net.nili`, `docs/stdlib.md`), Linux net runtime (`runtime/linux_net.nili`), fuzz diagnostic check, test recipes/fixtures, benchmark harness, Fibonacci workloads and project records. The pre-existing user changes remain separate in the working tree; see `git status --short`.  
TESTS_PASSED: Integrated Linux x86-64 `make all` and full `make test`, including `std_net.sh`, freestanding and three bootstrap generations. In a temporary archive of `60f4dd3`, overlaying `src/parser/{ast,parser}.nili`, `src/sema/{sema,type}.nili`, `src/ir/lower.nili`, and the field/using test scripts sufficed for the Linux field, using/defer, runtime socket, resolver and public socket tests.  
TESTS_FAILED: Clean archive `60f4dd3` builds both compiler stages and passes raw socket tests, but importing `std.net` rejects `private` fields. The integrated Linux worktree passed full `make test`, including `std_net.sh`.  
TESTS_NOT_RUN: Native macOS/Windows, packaged release artifacts, sanitizer, real VS Code, full cross-language benchmark matrix.  
BLOCKERS: The public socket commit needs the recovered compiler changes for a clean checkout. Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: `git status --short`; `make all`; `sh tests/linux_net.sh build/nili`; `sh tests/net_resolve.sh build/nili`; `sh tests/std_net.sh build/nili`; `make test`.
