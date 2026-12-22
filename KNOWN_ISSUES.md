# Known issues and limits

| ID | Status | Impact |
|---|---|---|
| NILI-104 | Scope of evidence | Covered nested moves, capture and rollback cases passed. Static checks and the finite test matrix are not a proof of memory safety. |
| NILI-115 | Toolchain availability | The system Arch LLVM lacks static archives. Static link was verified separately with matched Debian LLVM/LLD 23.1.7 in a private prefix. The other release hosts are not verified. |
| NILI-121 | Current replay boundary | Payloads stay attached to their selected records. Replay does not reproduce worker scheduling or guarantee a global request order. |
| NILI-122/123 | Native host verification gate | Windows environment encoding and wall-clock deadline semantics remain open; a native Windows host is required for the acceptance cases. |
| NILI-130 | Current boundary | Startup and main are reported conservatively. Capability reporting is not a sandbox; `run`, `build` and `test` do not apply it as runtime policy. |
| NILI-150 | Source finding | A project’s locked package identity is not checked when choosing all cached import sources. |
| NILI-160 | Clean-checkout prerequisite | Raw Linux sockets and the DNS-only checkpoint are reproducible. The public socket commit needs field visibility and `using` from the recovered compiler worktree; archive acceptance is pending. `std.http` still uses `curl`. |
| NILI-180 | Current limit | Basic LSP works in a Linux single-document test; multi-document overlays and VS Code integration are not verified. |

Hosted macOS and Windows, Linux variants other than x86-64, and alternate LLVM versions are `NOT_VERIFIED` for the current worktree. CI configurations are plans for execution, not observations. Source findings are not treated as reproduced failures unless linked to an observed test in [TEST_MATRIX.md](TEST_MATRIX.md).
