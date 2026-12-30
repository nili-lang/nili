---
name: nili
description: Write, fix, test and debug programs in the Nili language. Use for any work on .nili files or nili.toml, when the user mentions Nili, or when a nili command reports an error or a panic.
---

# Nili

Nili is a small statically typed language, and not Rust, Go or Python. Code written from memory of those will
not build, so read the guide before you write any.

## Every time

1. Run `nili docs`. It prints the whole language on a few pages, for the version that is installed.
2. Run `nili docs std` for the std modules and `nili docs json` for what std.json has. Don't call a function you
   have not seen there or in the project.
3. After each change run `nili check --json file.nili`. Most errors have a `help` that says what to do. Fix them
   all and check again, type errors only show up once the syntax errors are gone.
4. Run `nili test file.nili`, which runs each `func test_name()`. Add one for each function that does real work, with
   `assert(a == b)`, which shows both values when it fails. `nili test file.nili name` runs only some.
5. Run `nili fmt file.nili`.

`nili outline file.nili` lists the declarations of a file, and `nili info file.nili 12:5` gives the type of the
name at line 12, column 5.

## What goes wrong most

- `&x` and `&mut x` go into a call, a variable or a result, never into a struct or a `Vec`. Keep a `pool.Key` or an
  index there, or own the value. Once what a reference looks into changes or moves, the reference is over.
- `x = 1;` declares a variable that can't change, `mut x = 1;` one that can. It is never `let x = 1;`.
- It is `len(v)` and not `v.len()`, and `f"{a}{b}"` and not `a + b` for text.
- A name in a `match` pattern is always a new one. To compare with a variable write `n if n == limit =>`.
- Don't reach for `ikwid { }` to get past an error. It is for C and raw memory only.

## When it is about

- **A panic that depends on input:** build the program, run it with `NILI_RECORD=crash.rec` set, then
  `nili replay crash.rec file.nili` gives the same panic each time.
- **It is too slow:** `nili profile file.nili args` says in which functions the time goes, start there and not with a guess.
  `nili bench --json file.nili > old.json` before a change and `nili bench --against=old.json file.nili` after it say
  whether it helped, for every `func bench_name()`.
- **Which lines have no test:** `nili test --coverage file.nili`.
- **A package's names:** `nili docs name` shows everything `pub` in a package from nili.toml with its comments, and
  `nili docs .` the same for this project.
- **For other systems and languages:** `nili build --target windows` (or `macos`, `linux`, `linux-arm`) builds for that
  system from here, `nili build --lib` makes a library of the `extern func`s with a body and a `.h` for C and Python.
- **Looking inside a run:** `nili debug file.nili` opens gdb or lldb at the first line of main, with values shown like
  `print` does. gdb takes its commands from a pipe too: `printf 'break file.nili:12\nc\ninfo locals\n' | nili debug file.nili`.
- **Code you did not write:** `nili caps file.nili` shows whether it can reach files, the network, other programs,
  the environment or unchecked code, before you run it.
- **Changes that must happen together:** `undo { }` takes them back when a `?` or a returned `Err` leaves it.
- **C libraries:** https://www.nili-lang.org/docs/talking-to-c
- **Kernels and other code without an os:** https://www.nili-lang.org/docs/freestanding-builds

No `nili` command? https://www.nili-lang.org/install has it for Linux, macOS and Windows.
