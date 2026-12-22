# Progress

CURRENT_PHASE: Phase 7, Akis Linux integration (downstream of NILI-160).  
CURRENT_TASK: NILI-170 — Linux HTTP/HTTPS streaming and WebSocket acceptance VERIFIED.  
LAST_VERIFIED_TASK: Akis delivers HTTPS chunks incrementally and serves WSS on the same routes as WS, including fragmented messages and protocol rejection.  
NEXT_TASK: Measure long-lived streaming and WebSocket behavior under concurrent clients before making throughput or backpressure claims.  
BASELINE_COMMIT: Nili `a9cafa66b5` and `90a372a637`; Akis `c945243822` and `804a64218b`, all on local `main` branches. No push or release.  
MODIFIED_FILES: Nili `std/http.nili`, `std/text.nili`, and stdlib documentation. Akis shared HTTP/HTTPS dispatcher, streaming and WebSocket routes, demos, integration fixtures and link flags.  
TESTS_PASSED: Clean Linux x86-64 `make all`; `stdlib_boundaries` golden fixture; `sh tests/std_http.sh build/nili`; `sh tests/std_tls.sh build/nili`; `python3 tests/http_request_limits.py build/nili`; `sh tests/tools.sh build/nili`; Akis `make test examples` with that compiler: 10 unit tests, real Linux integrations, and five `-O3` example builds.  
TESTS_FAILED: No outstanding failure in this checkpoint's build or tests.  
TESTS_NOT_RUN: Full Nili regression in this checkpoint; native macOS/Windows; packaged release artifacts; sanitizers; VS Code; performance benchmarks.  
BLOCKERS: Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: From Nili, `make all`; `python3 tests/http_request_limits.py build/nili`; `sh tests/std_tls.sh build/nili`; from Akis, `make test examples NILI=/absolute/path/to/nili/build/nili`.

The earlier Linux integration baseline also passed the full Nili regression suite, including private fields, `using`, native sockets, offline release artifact verification, freestanding mode, bootstrap and multi-file LSP. See `TEST_MATRIX.md` for its coverage.
