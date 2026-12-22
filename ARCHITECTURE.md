# Architecture and source audit

The released seed compiler builds stage1 at `-O0`; stage1 builds `build/nili`. Both read the same Nili source. `Makefile` selects a host linker and embeds runtime, standard-library and documentation text. `tests/bootstrap.sh` asks the compiler to build two more generations, compares their LLVM IR, and compares their stripped executables on Linux. This is a bootstrap fixed point, not proof of reproducible release archives.

```mermaid
flowchart LR
    CLI[CLI or editor request] --> Loader[Source and module loader]
    Loader --> Lex[Lexer]
    Lex --> Parse[Parser / AST arenas]
    Parse --> Sema[Symbols, types, ownership]
    Sema --> IR[Typed slot IR and cleanup]
    IR --> LLVM[LLVM C API and object emission]
    LLVM --> Link[Host linker]
    Runtime[Embedded runtime and std] --> Link
    Lex --> Fmt[Token-based formatter]
    Sema --> Clients[LSP / MCP / diagnostics]
```

| Component | Current maturity and source | Boundary / debt |
|---|---|---|
| Lexer | `src/lexer/lexer.nili`: `next`, `number`, `string_literal`, `format_string`, Unicode escapes, ASCII identifiers and byte columns; token goldens. | Physical EOF is distinguished from raw NUL, and comments are skipped iteratively. Malformed encoding coverage is still limited. |
| Parser / AST | `src/parser/parser.nili`: recursive-descent precedence, postfix expressions, pattern/trait grammar, bounded recovery and recursive syntax; `src/parser/ast.nili`: indexed arenas, source tokens and import edges. | Recovery retains the next column-one declaration after progress; the AST is not lossless. Expression height is checked separately from parser recursion, covering iteratively parsed chains. |
| Module loader and symbol table | `src/main.nili`: `load`, import traversal, local qualifier uniqueness and cycle detection; `src/sema/sema.nili`: `scope_find`, `lookup`, `lookup_in`, `find_import`. Local names, imports, and embedded std share one compilation. | Package imports verify locked package identity offline; no general import aliases. |
| Type inference and generics | `src/sema/type.nili`: primitive and compound type IDs; `src/sema/sema.nili`: `resolve_type`, `unify`, `infer_from_values`, instance queue. Static specialization per declaration and argument IDs. Call arguments and expected type drive inference in the declaration’s module namespace. | No explicit call-site type arguments; other type ergonomics are not promises (NILI-105). |
| Traits | Sema `resolve_trait`, `has_impl`, `check_trait_methods`; static bounds resolve by declaration, with rigid owner arguments during generic signature checks. Built-ins are `Show`, `Eq`, `Ord`, `Iter`. | No dynamic trait values or associated types (NILI-105). |
| Ownership / flow | Sema `move_variable`, `take`, `check_borrows`, `save_moves`, `check_defer`, `check_using`; lexical moves, partial field tracking, call-only borrows, flow joins, deterministic cleanup. | Coupled to AST form and path snapshots; loop/branch joins, borrowed captures and `undo` interaction need explicit flow cases (NILI-104). |
| IR / lowering | `src/ir/ir.nili` typed slots/operands/blocks; `src/ir/lower.nili`: `drop_from`, `lower_stmt`, specialization and globals; `src/ir/number.nili` number lowering. | `Module.validate` checks structural references and block termination before IR printing and translation; LLVM checks SSA and native IR types. |
| LLVM backend | `src/codegen/codegen.nili`: target setup before IR emission, explicit runtime attributes, nominal LLVM aggregate cache and LLVM optimization pipeline. `src/codegen/llvm.nili`: handwritten C API declarations. | Target data drives native and DWARF layout; LLVM verifies IR before passes. LLVM 23.1.7 tested locally, other toolchain/platform results are not inferred. |
| ABI / linking / platform | `src/link/{linux,macos,windows,lld}.nili` drives host LLD; `src/main.nili` uses an external linker when required; `src/platform.nili` handles compiler-side processes and paths. C FFI accepts scalars and raw pointers, copies string arguments for calls. | No general C aggregates or varargs contract. Hosted target is the build host; freestanding emits x86-64, AArch64 and RISC-V ELF objects. The Makefile tracks effective toolchain inputs, and hosted linker prerequisites are reported when no C driver can fall back. |
| Runtime | `runtime/core.nili`: collections, checked heap growth, decoding and views; `runtime/os.nili`: panic, file/process helpers and recording; `runtime/posix_process.nili`: argv-native launch and stdio redirection; `runtime/{linux,macos,windows}.nili`: host operations; `runtime/bare.nili`: freestanding subset. | Panic exits without cleanup. Replay retains per-call payloads, not a deterministic scheduler. POSIX worker startup releases attributes on success and failure. Windows encoding/deadline parity remains open (NILI-122/123). |
| Capability system | Sema `uses_cap` tracks startup and function effects; CLI and MCP reuse one checked analysis per report. | Conservative startup/main reachability through generic instantiations and function values. It does not constrain execution. |
| CLI and package tools | `src/main.nili` build/check/run/test/docs/caps; testing discovers root declarations from the AST and selects a separate backend entry. `src/pkg.nili` manages manifests, staging, identity-keyed caches and `nili.lock`. | Cache entries are keyed by URL hash and locked commit, and checkouts are verified offline against `nili.lock` at import time. |
| Formatter | `src/fmt/fmt.nili` token layout, then verifies token and comment preservation. CLI, LSP and MCP share the formatter and its lexical diagnostics. | A lexical failure leaves the source unchanged and produces an error rather than LSP edits. This is not a full semantic check. |
| LSP / MCP | `src/main.nili` analyzes sources and serves both protocols; `src/lsp/lsp.nili` handles framing/positions. LSP has diagnostics, hover, definition and formatting; MCP negotiates `2025-06-18`, publishes full schemas including `nili_caps`, and validates request framing and typed arguments. | Import overlays currently cover only the active file; multi-file overlays and Windows protocol coverage need verification (NILI-180). |
| Standard library | `std/{c,http,json,math,os,random,text,thread,vec}.nili`; boundaries, ownership and error conventions documented in `docs/stdlib.md`. `std.text` provides strict UTF-8/hex/line helpers (`&Vec[u8]`/`str`); `std.os` provides env/temp/path/file-removal helpers. `std/http.nili` still calls a `curl` process. | No in-process networking contract yet; macOS/Windows native runs remain open (NILI-160). |
| Tests, build and CI | Shell golden, run, errors, tooling, book, freestanding, fuzz and bootstrap suites. Linux requires a mutation watchdog and checks generated grammar with a separate child deadline, formatter invariants and native output at O0/O3. `.github/workflows/ci.yml` defines Linux/macOS/Windows tests and packaging. | Mutation watchdog is not mandatory on other hosts; benchmark measurements are Linux only. Release needs artifact validation and attestable inputs (NILI-190). |

Platform and toolchain statements above describe source and CI configuration. Observed runs are tracked in [TEST_MATRIX.md](TEST_MATRIX.md), not inferred from workflow definitions.
