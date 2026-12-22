# Design decisions

| ID | Decision | Rejected alternative / rationale |
|---|---|---|
| D-001 | Keep the compiler and runtime self-hosted; LLVM emits objects and LLD links native output. Validate with a multi-generation fixed point. | A second compiler implementation would need to duplicate language semantics. Keep the release seed narrowly responsible for bootstrapping. |
| D-002 | `defer` is block-scoped and evaluates its body on exit. Pending use constrains moves for just the enclosing registration scope; nesting and borrowed closures do not shorten that scope. | [Go’s function-return defer](https://go.dev/ref/spec#Defer_statements) evaluates arguments at registration; applying it would change both capture timing and loop cleanup. [Zig’s lexical defer](https://ziglang.org/documentation/master/#defer) is a closer comparison, but Nili enforces ownership at the binding and does not unwind on panic. |
| D-003 | `using` means deterministic release through a consuming `close(self)`, separate from dropping owned memory. | No universal implicit resource destructor or error-discarding destructor return. Code that needs a fallible `flush` or commit must perform it explicitly. |
| D-004 | Keep unmarked struct fields visible as before; `private` selects declaring-file visibility. Track the same declaration through type aliases and specialization. | Do not adopt [Rust’s default and restricted visibility hierarchy](https://doc.rust-lang.org/reference/visibility-and-privacy.html) without a language decision; all fields becoming private would break existing clients. |
| D-005 | Add no new language constructs to serve speculative framework requirements. Validate reusable core behavior first. | Defer associated types, new capture modes, compile-time execution and concurrency syntax until a use case requires a contract not expressible by current generics, static traits, borrowed closures or bounded thread APIs. |

## Technical comparisons

- [Odin’s `defer`](https://odin-lang.org/docs/overview#defer-statement) and [Swift’s cleanup statements](https://docs.swift.org/swift-book/documentation/the-swift-programming-language/errorhandling/#Specifying-Cleanup-Actions) also favor scope exit. Keep Nili’s rule that an owned binding is pinned only while its registered cleanup remains pending.
- [C++ RAII](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines.html#Rr-raii) and [Nim’s destructors and moves](https://nim-lang.org/docs/destructors.html) show how deterministic cleanup and moves can coexist. Nili does not infer an OS close from dropping a value: `using` names the resource boundary and keeps memory drop separate.
- [Swift’s generic requirements and associated types](https://docs.swift.org/swift-book/documentation/the-swift-programming-language/generics/) are a reference for checking requirements against declared signatures, not a reason to adopt associated types. First make Nili’s existing static conformance rules complete.
