# Random programs

Makes random nili programs that follow the rules of the language and checks that the compiler gets them right,
with [ephyra](https://github.com/datadog-labs/ephyra). `make test` does not run it, it needs cargo.

```
make                                             # build/nili, or NILI=path for another one
cd tests/ephyra
cargo test -- --nocapture                        # a minute
EPHYRA_BUDGET_MS=600000 cargo test -- --nocapture
EPHYRA_FAILURES=10 cargo test -- --nocapture     # goes on after the first failure
```

- `tests/levels.rs`: a program built with `-O0` and with `-O2` prints the same, panics at the same place and ends with
  the same code.
- `src/lib.rs` makes the programs and shrinks the ones that fail. They have numbers of every size, `String`, `Vec`,
  arrays, structs, enums, globals, `&` and `&mut` parameters, loops, `match` and `undo`.

A failure prints the smallest program it found and an `EPHYRA_REPLAY=` that makes it again. When it is a compiler bug,
the small program goes to `tests/run` with the fix. "does not build" is a rule the generator does not know, or a
program the checker is wrong about.

Not in the programs yet: `Map`, `Box`, closures, generics, traits, threads and recursion. A bug that is the same at
both levels is not seen.
