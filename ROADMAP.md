# Nili roadmap

Source of record: [architecture and audit](ARCHITECTURE.md), [task backlog](TODO.md), [verification](TEST_MATRIX.md), [checkpoint](PROGRESS.md). Preserve the self-hosted compiler, the Nili source language, and the static ownership model.

| Phase | Dependency | Exit evidence |
|---|---|---|
| 0 · Baseline/audit | Existing working tree | Recovered changes, full host suite and bootstrap, architecture and prioritized known gaps. A local baseline pass is not a release or cross-platform result. |
| 1 · Language core | 0 | Defined module/type identity, generics and traits, and consistent move/borrow/cleanup across control flow; positive, negative, and runtime tests. |
| 2 · Compiler | 1 | Bounded frontend recovery, validated lowering and target/ABI contracts, consistent optimized output, and actionable link diagnostics. |
| 3 · Runtime | 1, 2 | Allocator, text, FFI, process/thread and resource contracts with explicit host coverage. |
| 4 · Quality/performance | 1–3 | Portable deterministic regression/fuzzing, optimization comparisons, measured compiler/runtime baselines, and sanitizer evidence where supported. |
| 5 · Tooling/stdlib | 1–4 | Reproducible package inputs and stable core, memory, text, collections, I/O, process, encoding and synchronization layers. Integrate established libraries for TLS/cryptography; do not invent primitives. |
| 6 · Native networking | 1–5 | Local IPv4/IPv6 TCP/UDP/DNS, deadlines and lifecycle, real loopback tests, then vetted TLS, HTTP/streaming/WebSocket. No curl replacement before this gate. |
| 7 · Web framework | 6 | Nili-native routing, middleware, errors, validated input, streaming, backpressure and shutdown; runnable REST/CRUD/upload/WebSocket/database examples. |
| 8 · Editor tooling | 1, 5 | Shared multi-file source model, encoding negotiation, navigation/refactoring and completion; reproducible VSIX and real editor verification. |
| 9 · Release | Relevant preceding gates | Exact platform artifacts, reproducible bootstrap/release, compatibility and migration docs; no publication without authorization. |

For every gate: resolve applicable P0/P1 tasks, rebuild from source, check the self-hosting generations, run the full regression matrix, record positive/negative tests and any unavailable platforms, and update the spec and compatibility notes. A green suite does not establish memory safety or complete a phase by itself. Performance claims require comparable measurements; use [BENCHMARKS.md](BENCHMARKS.md).

Phases 1 and 2 have verified Linux x86-64 gates: core/compiler P0/P1 acceptance, full regressions, self-hosted bootstrap, and shared-to-static LLVM switching passed. Phase 3's Linux runtime work is verified; its cross-platform gate remains open. Linux Phase 4 work is verified, and Linux Phase 5 started with NILI-150 verified (package identity cache and offline lock verification). See [TEST_MATRIX.md](TEST_MATRIX.md) and [BENCHMARKS.md](BENCHMARKS.md) for observed evidence. Networking and editor implementation gates remain closed.

Task loop: discover → analyze → design → cases → implement → build → verify → regression → review → document → checkpoint → next task. Put real results in the task and checkpoint; unsupported/unobserved platforms are `NOT_VERIFIED`.
