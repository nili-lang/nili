# Random programs

Makes random nili programs and checks that the compiler gets them right, with
[ephyra](https://github.com/datadog-labs/ephyra). `make test` does not run it, it needs cargo, and clang for
`tests/memory.rs`.

```
make                                             # build/nili, or NILI=path for another one
cd tests/ephyra
cargo test -- --nocapture                        # a minute
EPHYRA_BUDGET_MS=600000 cargo test -- --nocapture
EPHYRA_FAILURES=10 cargo test -- --nocapture     # goes on after the first failure
```

- `tests/levels.rs`: a program built with `-O0` and with `-O3` prints the same, panics at the same place and ends with
  the same code.
- `tests/memory.rs`: a program the checker lets through never touches memory that is gone, frees it twice or leaks it,
  watched by AddressSanitizer. And an `undo` that fails leaves everything as it was.
- `tests/fmt.rs`: `nili fmt` changes how a program looks and nothing else.
- `src/lib.rs` makes programs that follow the rules, and shrinks the ones that fail. They have numbers of every size,
  `String`, `Vec`, arrays, structs, enums, globals, `&` and `&mut` parameters, loops, `match` and `undo`.
- `src/risky.rs` makes programs that move, lend and change values without a thought, with slices, `Map`, `Box`,
  closures and threads too, and texts of the lengths where a `String` gets another kind of memory. The lines the
  checker refuses are taken out until it takes the rest.

`tests/memory.rs` builds with `-O0`, where boxes and short texts come from malloc. To try the lists they come from
otherwise, build a nili with a small `BOX_BATCH` (in `runtime/os.nili` and `src/codegen/codegen.nili`), `BOX_CHUNK` and
`box_limit`, and give it to `tests/levels.rs`: chunks then go back to the system all the time, and a program that
touches one crashes.

A failure prints the smallest program it found and an `EPHYRA_REPLAY=` that makes it again. When it is a compiler bug,
the small program goes to `tests/run` with the fix. "does not build" is a rule the generator does not know, or a
program the checker is wrong about.

Not in the programs yet: traits, recursion and generic types. A bug that is the same at both levels and
touches no wrong memory is not seen, and neither is a slice of a local array used after the block of that array.
