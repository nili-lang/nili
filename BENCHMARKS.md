# Benchmarks

## Existing harness

`python3 bench/run.py [name ...]` builds Nili/C/Rust versions of `fib`, `sieve`, `sum`, `push`, `strings`, `map`, `sort`, `nbody`, `trees`, and `matmul`. It compares stdout, then uses Hyperfine for wall time, peak RSS and instructions. Current options are Nili default O2, C `-O2`, Rust `-C opt-level=3`; do not call these identical optimization settings. Harness portability/exit checking is tracked by NILI-140.

## Measurement protocol

- Record compiler and linker versions, host architecture, exact input and optimization flags, sample count, output checks and cache state. Keep the before and after runs in the same environment.
- Keep startup (`--version`), compiler work (`check`, native build), native execution, and bootstrap timings separate. Use a temp directory for outputs and warm the runtime cache explicitly before steady-state builds. Measure cold-cache behavior separately.
- Record elapsed time, Linux peak RSS, and generated binary bytes. Timing claims require both baseline and candidate measurements; a correctness regression is not a benchmark result.
- Performance matrix: startup, check and native build; compiler peaks/size and bootstrap; allocator/growth, strings and collections; integer/float and generic overhead. Cross-language samples must use equivalent inputs and algorithms and validate output and exit status. Record unsupported metrics as not measured.

## NILI-103 smoke comparison

Linux x86-64; LLVM/LLD 23.1.7; Nili 0.5.0, immediately before/after the import collision fix. `CLOCK_MONOTONIC` wall time (`time.perf_counter_ns`), Linux `wait4` RSS (includes pre-exec overhead), seven samples after one warmup per command, temporary `XDG_CACHE_HOME` populated by one `examples/hello.nili` build per compiler. All measured commands exited 0; `hello` output matched `examples/hello.out` after appending the exit line.

| Workload | Before median ms | After median ms | Before median peak MiB | After median peak MiB |
|---|---:|---:|---:|---:|
| `build/nili --version` | 7.32 | 7.36 | 36.40 | 36.35 |
| `build/nili check examples/json.nili` | 8.37 | 8.29 | 37.88 | 37.90 |
| `build/nili build examples/hello.nili -o <temp>/hello` | 14.03 | 14.00 | 65.40 | 65.54 |
| `<temp>/hello` | 0.42 | 0.41 | 15.27 | 15.15 |

Generated executable: 77,960 bytes in both runs. These are smoke samples, not evidence of a performance improvement or an import-heavy scaling bound. Cross-language suite, allocation/collection microbenchmarks and bootstrap timing were not run.

## Phase 1 smoke checkpoint

Same small workload and sampling method, compared with the NILI-103 post-fix snapshot. This comparison includes all intervening core changes; it cannot isolate a single patch.

| Workload | Earlier median ms | Phase 1 median ms | Earlier median peak MiB | Phase 1 median peak MiB |
|---|---:|---:|---:|---:|
| Startup | 7.36 | 7.50 | 36.35 | 36.52 |
| Check JSON example | 8.29 | 8.57 | 37.90 | 37.97 |
| Build hello | 14.00 | 14.52 | 65.54 | 65.48 |
| Execute hello | 0.41 | 0.46 | 15.15 | 15.36 |

Generated executable remained 77,960 bytes. Small positive timing differences are observed, but seven samples on these workloads do not establish a repeatable regression or characterize a large compilation.

## Phase 2 parser/build smoke checkpoint

Linux x86-64, LLVM/LLD 23.1.7, Nili 0.5.0. Standalone Python, one warmup per workload, seven samples after warming a temporary `XDG_CACHE_HOME`. Compared with the earlier Phase 1 checkpoint, not a controlled A/B for a single patch.

| Workload | Median ms | Median peak MiB |
|---|---:|---:|
| Startup | 8.01 | 36.69 |
| Check JSON example | 8.95 | 38.03 |
| Build hello | 14.67 | 65.63 |
| Execute hello | 0.99 | 9.71 |

Hello output and exit status matched the fixture; size remained 77,960 bytes. `wait4` RSS includes the timing child's pre-exec footprint; do not interpret the changed sub-millisecond execution and RSS numbers as codegen regressions or gains.
