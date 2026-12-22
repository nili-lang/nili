# Changelog

## Unreleased

- `using` scopes acquire and close owned resources with a consuming `close(self)`. Cleanup runs after body defers on lexical exit, including `return`, `?`, `break`, and `continue`, but not on panic.
- Struct fields can be marked `private` in the defining module; outside that module, a struct with private fields must be obtained without a struct literal. Default display omits private fields.
- Locals created in `defer` bodies can move there. Values used by a pending defer become movable again after its registering scope exits.
- Loop iteration bindings can shadow outer names without assigning to them.
- Formatting preserves a final line comment without a trailing newline, on the command line and in the language server.
- Truncated formatted-string escapes report a source error instead of panicking the compiler.
- Raw NUL bytes in source are rejected instead of being treated as end of file; `\0` still works in literals.
- A file that imports different modules with the same short name now reports both targets instead of silently choosing the first.
- Generic inference distinguishes types declared in different modules, even when their short names match.
- A trait implementation that adds type parameters to a trait method reports a source error on both concrete and generic types.
- Trait methods on generic types must match the declared signature even when no code instantiates the type. Function types preserve the identity of nominal parameter and result types.
- Bounds and implementations can name an imported `pub trait` as `module.Trait`. Bare names no longer find traits declared in other files.
- Private fields no longer prevent a struct from displaying when the hidden field is a function or raw pointer.
- Ownership analysis checks every `continue` and keeps moves made before `break` or a loop that might not run.
- Both arms of an `if` expression can move the same local without a false use-after-move error.
- Optimized builds preserve stores observed through pointers handed to a new thread or retained by a foreign function.
- Cross-module declarations of an external function now reject incompatible C signatures and multiple definitions.
- Parser recovery reports the next malformed declaration even when its first token is where the previous declaration failed.
- LLVM keeps same-named structs and enums from different modules distinct, preserving their size and alignment.
- `-l` includes the target triple and data layout. Debug metadata uses the target layout, including packed field alignment.
- The compiler diagnoses malformed internal IR before printing it or sending it to LLVM.
- Long comment runs do not consume the parser stack. Excessive nesting, deep infix/postfix expression trees and value-match chains report a source error.
- With no C link driver, the compiler reports the built-in linker's failed prerequisite or unresolved symbol.
- Changing the compiler's LLVM/LLD link configuration rebuilds its stages without `make clean`; missing static LLVM archives are reported before replacing a compiled stage.
- Oversized `String`, `Vec` and `Map` allocations report `out of memory` before capacity arithmetic overflows. Replay rejects negative or out-of-range argument counts before allocation.
- Replay rejects malformed records with the input number and keeps each worker's payload attached to its selected record.
- POSIX worker startup frees its attributes on success or failure and falls back to serial work when thread setup fails.
- `std.os.run` starts POSIX executables without a shell, reports capture-file errors and rejects NUL bytes in program names and arguments. `std.os.shell` still interprets shell syntax.
- Capability reports include effects during startup and across checked generic instances. A source error produces diagnostics instead of a capability report.
- Formatter errors include line and column. LSP reports malformed input as a request failure without proposing edits.
- `run` passes build-like arguments to the child unchanged; `fmt` without files reports a usage error. `test` finds top-level tests regardless of whitespace and preserves the original `main`.
- `nili mcp` negotiates protocol version `2025-06-18`, includes `nili_caps` in `tools/list`, and returns JSON-RPC `-32602` on missing or wrongly typed tool arguments.
- Package cache directories are keyed by repository URL hash and locked commit, and imports verify the locked checkout offline against `nili.lock` without fetching.
- Added `std.text` helpers (`from_bytes`, `to_hex`, `from_hex`, `lines`) and `std.os` helpers (`path_join`, `path_dir`, `path_base`, `path_ext`, `temp_dir`, `env_or`, `remove_file`), documented in `docs/stdlib.md`.
- Hosted Linux adds `std.net.resolve` for IPv4/IPv6 hostname resolution. Capability reports classify it as `network`.
