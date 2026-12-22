# Progress

CURRENT_PHASE: Phase 7, Akis Linux integration (downstream of NILI-160).  
CURRENT_TASK: NILI-170 — framework lifecycle and persistent database example.  
LAST_VERIFIED_TASK: Bounded server HTTP framing and TLS peer isolation in Nili; validated binary multipart and TLS recovery in Akis.  
NEXT_TASK: Finish graceful shutdown and run the persistent CRUD example across a restart.  
BASELINE_COMMIT: Nili `baa64023fc` and `aa370a8c53`; Akis `0d49dd061e` and `52c90e0ccf`, all on their local `main` branches. No push or release.  
MODIFIED_FILES: For Nili, `std/http.nili`, `std/tls.nili`, `runtime/linux_net.nili` and HTTP/TLS/MCP regression tests. For Akis, `src/akis.nili`, `README.md` and HTTP/TLS/multipart tests.  
TESTS_PASSED: Clean Linux x86-64 `make all`; `sh tests/std_http.sh build/nili`; `sh tests/std_tls.sh build/nili`; `python3 tests/http_request_limits.py build/nili`; `sh tests/tools.sh build/nili`; full Akis `make test` with that compiler; all four Akis examples built with `-O3`.  
TESTS_FAILED: No outstanding failure in this checkpoint's build or tests.  
TESTS_NOT_RUN: Full Nili regression in this checkpoint; native macOS/Windows; packaged release artifacts; sanitizers; VS Code; performance benchmarks.  
BLOCKERS: Native Windows and macOS acceptance remains separate.  
RESUME_COMMANDS: From Nili, `make all`; `python3 tests/http_request_limits.py build/nili`; `sh tests/std_tls.sh build/nili`; from Akis, `make test NILI=/absolute/path/to/nili/build/nili`.

The earlier Linux integration baseline also passed the full Nili regression suite, including private fields, `using`, native sockets, offline release artifact verification, freestanding mode, bootstrap and multi-file LSP. See `TEST_MATRIX.md` for its coverage.
