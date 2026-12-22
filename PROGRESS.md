# Progress

CURRENT_PHASE: Phase 7, Akis Linux integration (downstream of NILI-160).  
CURRENT_TASK: NILI-170 — Linux acceptance VERIFIED.  
LAST_VERIFIED_TASK: Akis SQLite CRUD persists across restart; TCP, TLS and worker servers drain active handlers on shutdown.  
NEXT_TASK: Evaluate transport parity for Akis streaming and WebSocket routes on HTTPS; do not assume support from buffered HTTPS coverage.  
BASELINE_COMMIT: Nili `baa64023fc` and `aa370a8c53`; Akis `0d49dd061e`, `52c90e0ccf`, `43e5fcad41` and `52064755a6`, all on their local `main` branches. No push or release.  
MODIFIED_FILES: Nili HTTP/TLS, Linux network runtime and scoped tests. Akis HTTP/multipart, TLS and shutdown listeners, SQLite example, integration tests and example build target.  
TESTS_PASSED: Clean Linux x86-64 `make all`; `sh tests/std_http.sh build/nili`; `sh tests/std_tls.sh build/nili`; `python3 tests/http_request_limits.py build/nili`; `sh tests/tools.sh build/nili`; Akis `make test examples` with that compiler: 10 unit tests, real Linux integrations, and all five examples built with `-O3`.  
TESTS_FAILED: No outstanding failure in this checkpoint's build or tests.  
TESTS_NOT_RUN: Full Nili regression in this checkpoint; native macOS/Windows; packaged release artifacts; sanitizers; VS Code; performance benchmarks.  
BLOCKERS: Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: From Nili, `make all`; `python3 tests/http_request_limits.py build/nili`; `sh tests/std_tls.sh build/nili`; from Akis, `make test examples NILI=/absolute/path/to/nili/build/nili`.

The earlier Linux integration baseline also passed the full Nili regression suite, including private fields, `using`, native sockets, offline release artifact verification, freestanding mode, bootstrap and multi-file LSP. See `TEST_MATRIX.md` for its coverage.
