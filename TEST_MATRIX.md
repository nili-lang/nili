# Test matrix

Verified environment: Linux x86-64, LLVM/LLD `23.1.7`, Nili `0.5.0`; base `9528ba6` plus the recovered worktree. Full `make test` passed after baseline recovery, lexer, module/trait and ownership checkpoints. The baseline’s first run stopped at `08-modules_1` (`missing func main`), then passed after the non-standalone documentation fence was corrected. The two-stage source build was explicitly forced with `make -W src/main.nili all` at recovery. `tests/using.sh` was rerun after adding the combined cleanup/rollback cases.

| Category | Command under the Makefile gate | Observed result |
|---|---|---|
| Lexer, parser/AST, semantics, IR | `sh tests/golden.sh build/nili` | PASS; truncated format escapes, raw NUL, recovery/cap, 40,000 comments, recursion limits and real native at-limit execution. Infix/postfix/mixed overflow diagnose in `-p`, `check`, `-i`, and `build`; wide bodies pass. A 123-arm value match runs; 200 flat and 70+70 nested arms diagnose. |
| Hosted linker diagnostics | `sh tests/link.sh build/nili`; separate Linux `bwrap` namespace with loader mapped only at `/deps` | PASS; unresolved symbol and no-driver note without `cc`; absent glibc libraries and the exact absent loader diagnosed, no output written. macOS and Windows NOT_VERIFIED. |
| Build invalidation | Default → explicit shared → same → default; separately shared → static → same using private Debian LLVM/LLD 23.1.7 | PASS; configuration changes rebuild both stages, identical settings preserve mtimes. System toolchain lacking archives stops without replacing compilers. Private static compiler has no dynamic LLVM/LLD dependency and passed `hello` and `tests/run.sh` outside the private library path. |
| Imports, nominal inference and trait visibility | `sh tests/modules.sh build/nili` | PASS; both import conflict orders, duplicates, separate scopes, cycles, nominal returns and callbacks, qualified traits/bounds, same-name identity and private trait rejection. |
| Module/private/generic fields | `sh tests/fields.sh build/nili` | PASS; access, constructor, alias, generic inference, indirect calls, private callback display, public callback rejection and custom generic `Show`. |
| `using`, `defer`, ownership | `sh tests/using.sh build/nili` | PASS; real files, normal/early/error/loop/nested exits, panic, active/released pins, captures and cleanup before rollback or successful commit. |
| C ABI and optimization parity | `sh tests/backend.sh build/nili` | PASS on Linux; post-spawn pointer handoff plus retaining extern at O0/O3, five cross-module extern signature/definition errors and a compatible native link. |
| Target data, size/alignment and DWARF | `make test` `backend.sh` recipe | PASS on Linux; target-specific LLVM dump, packed/padded member alignment and offsets, native output, and symbol sizes of x86-64/AArch64/RISC-V ELF objects. |
| Internal IR invariants | `make test` `backend.sh` recipe | PASS; real IR library rejects malformed terminators, branch/slot/function/operand references and argument spans before consuming them. Golden and native programs pass validation. |
| Hosted programs, FFI, CLI, formatter, LSP | `sh tests/run.sh build/nili` | PASS; formatter and Linux Python LSP test included. Both formatter modes reject raw NUL without changing the file. |
| Compile-fail diagnostics | `sh tests/errors.sh build/nili` | PASS; error goldens, closure/defer cases, malformed generic trait signatures and swapped rigid parameters, loop back edges and move joins. |
| Tool protocols/CLI | `sh tests/tools.sh build/nili` | PASS; JSON, local MCP transcript, package and capability checks. |
| Local mutation fuzz | `sh tests/fuzz.sh build/nili` | PASS; 200 seed-1 mutations. No claim about grammar fuzzing or sanitizer coverage. |
| Documentation | `sh tests/book.sh build/nili` | PASS after fix; standalone `nili` blocks, with output when specified. |
| Freestanding and FFI harness | `make test` `freestanding.sh` recipe | PASS; x86-64/AArch64/RISC-V ELF inspected; host C harnesses ran on Linux, including nine empty-heap/oversized-capacity cases reaching `panic: out of memory`. Cross-target execution not implied. |
| Replay argument limits | `sh tests/tools.sh build/nili` | PASS; recorded arguments replay normally; negative and out-of-range argument counts reject without trying to allocate. |
| Replay framing and workers | `sh tests/replay_threads.sh build/nili` | PASS on Linux; eight malformed records reject with the input number, minimum signed integer replays, and the controlled two-worker interleaving yields `first,second` (before: `second,second`). |
| Bootstrap | `make test` `bootstrap.sh` recipe | PASS; output IR equal across three generations and Linux stripped binaries byte-identical. |

macOS arm64, Windows x86-64, alternate LLVM versions, packaged release artifacts, real VS Code/VSIX, sanitizer and cross-target execution: `NOT_VERIFIED`. CI config does not count as evidence. For an interrupted `make test`, resume at the first incomplete group using the recipes in [Makefile](Makefile) so `llvm-nm`, `llvm-readelf`, `llvm-strip` and LLVM/LLD link flags match the build.
