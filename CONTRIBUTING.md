# Contributing to Nili

Bug reports, questions, docs and code are all welcome. You don't need to know compilers to help: a program that
should work and doesn't is already a good contribution.

## Reporting a bug

[Open an issue](https://github.com/nili-lang/nili/issues/new/choose) with the smallest program that shows it, what
you expected, what happened and what `nili --version` says. An error message that didn't help you counts as a bug.

Something that others could use to attack people goes to [SECURITY.md](SECURITY.md) instead, not into an issue.

## An idea for the language

Open an issue before you write code, with a program that is awkward today and how it would look with your idea.
Nili stays small on purpose, so a good idea can still get a no.

## Changing the code

[docs/building.md](docs/building.md) says what you need. Then:

```
make            # build/nili
make test       # everything, run it before you open a pull request
```

| where | what |
|---|---|
| `src/parser`, `src/sema` | reading a program and checking it, most error messages are in `sema` |
| `src/ir`, `src/codegen`, `src/link` | turning it into machine code |
| `src/main.nili` | the commands: `nili run`, `nili test`, `nili caps` and so on |
| `runtime` | what goes into every program |
| `std` | the standard library |
| `docs` | the language guide and the book, which are also on the website |

The compiler is built by the last release, so its own source can only use what that release has.

## Tests

A fix comes with a test that failed before it. A test is a program and what it should print:

- `tests/run` has programs that run. `name.nili` has its output in `name.out`.
- `tests/errors` has programs that must not compile. `name.out` has the exact error.
- `tests/tools` is for the commands, the cases are in `tests/tools.sh`.
- `tests/ephyra` makes random programs and compares `-O0` with `-O2`. It needs cargo and is not part of `make test`.

Every program in the book is built by `make test` too, so an example there has to work.

## Pull requests

- One change each, with a short title that says what it does.
- Format what you touched with `build/nili fmt file.nili`.
- Comments only where the code can't say why.
- If the language changes, change `docs/language.md` and `docs/llms.txt` with it.
- Tools of any kind are fine, but you should understand what you send and be able to answer questions about it.

What you contribute is under the [MIT license](LICENSE), like the rest of Nili.
