<img src="docs/logo/nili.svg" alt="Nili's logo, a blue seal" width="220">

# Nili

Nili is a small, statically typed language that compiles to native code through LLVM. It is memory safe without
a garbage collector and without lifetimes, because **a reference only lives for the call it is passed to**.

```
struct Account { owner: String, balance: int }

impl Account {
    func deposit(mut self, amount: int) { self.balance += amount; }
}

func describe(a: &Account) {
    print(a.owner, "has", a.balance);
}

func main() {
    mut a = Account { owner: String.from("tuna"), balance: 0 };
    a.deposit(50);
    describe(&a);
}
```

The rest of the design follows from that one rule:

- **Single owners.** Every value that owns memory has one owner. Passing it moves it, and the owner frees it.
- **References.** A reference is only an argument, so there is nothing to annotate and the borrow checker looks
  at one call at a time.
- **Packages from git.** `nili.pkg` lists `name url tag`, `nili get` fetches them and pins each tag's commit in
  `nili.lock`, so a tag moved later is caught.
- **What a program can touch.** `nili caps app.nili` lists whether it can reach files, the network, other
  programs, the environment or unchecked code, with the calls that lead there, and `--deny network,programs`
  turns that into a check a build can fail on.
- **Crashes you can run again.** With `NILI_RECORD=crash.rec`, a program that panics leaves its inputs behind,
  and `nili replay crash.rec app.nili` runs it on exactly those again: args, stdin, files, environment, clock
  and what other programs gave back.
- **Threads without data races.** `thread.map`, `thread.each` and `thread.both` spread work over the cores, and
  the checker rejects a program where two threads could touch the same variable, with no lifetimes to write.
- **ikwid.** Calling C and reading raw memory need an explicit `ikwid { }`, short for "I know what I'm doing".
  Every unchecked line in a program is easy to find.
- **Errors.** Most errors come with a `help:` line that says how to fix them.
- **Kernels.** `nili build --freestanding` makes an object with no libc for x86_64, aarch64 or riscv64.
  `String`, `Vec` and `Map` still work there. Raw pointers, bit operators, packed structs, aligned variables,
  inline assembly and `extern func` entry points are there for the code that talks to hardware.
- **Coding agents.** `nili check --json` and `nili test --json` give results a program can read, `nili mcp` is a
  [Model Context Protocol](https://modelcontextprotocol.io) server that checks, runs and tests Nili, and
  [docs/llms.txt](docs/llms.txt), also printed by `nili docs`, is the language on a few pages. With Claude Code:
  `claude mcp add nili -- nili mcp`, or start with `nili new app`, which sets that up and a hook that checks each
  file as soon as Claude Code changes it. `std.json`, `std.http` and `os.run` are there for writing agents in Nili,
  like [examples/agent.nili](examples/agent.nili).

[The Nili book](docs/book/README.md) teaches the language step by step, [docs/why.md](docs/why.md) explains the
ideas, and [docs/language.md](docs/language.md) is the full language.

## Install

Download the archive for your system from the [releases](https://github.com/nili-lang/nili/releases) and put
`nili` on your `PATH`. That is all it needs, nili links programs by itself.

| system | archive |
|---|---|
| Linux | `nili-vX-linux-x86_64.tar.gz` |
| macOS | `nili-vX-macos-arm64.tar.gz` |
| Windows | `nili-vX-windows-x86_64.zip` |

A C compiler is only used for a program that links C libraries or objects of its own: `cc` on Linux and macOS,
`clang` of an [MSYS2](https://www.msys2.org) CLANG64 shell on Windows. v0.3.0 and older need it for every program.

```
nili build hello.nili -o hello
./hello
```

`nili run hello.nili` does both in one step and cleans up after.

On Windows the program gets `.exe` at the end of its name. It only needs Windows itself to run, reads its
arguments and file names as UTF-8, and writes its output byte for byte, with `\n` and not `\r\n`.

## Build from source

You need clang, LLVM 23 and the LLD 23 libraries: from your package manager on Linux (`liblld-23-dev` on Debian and
Ubuntu, `lld` on Arch), `brew install llvm lld` on macOS, and on Windows
`pacman -S make mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-lld mingw-w64-clang-x86_64-llvm` in an MSYS2
CLANG64 shell.

```
make            # build/nili
make test       # what the compiler says about small files, programs that run, the book, and nili building itself
```

The compiler is written in Nili, so it takes a Nili to build it. The first `make` downloads a released one, which
[boot.sh](boot.sh) names together with its checksum. To use your own, pass `make NILI=/path/to/nili`.

On macOS, pass where Homebrew has them:
`make LLVM_CONFIG=$(brew --prefix llvm)/bin/llvm-config LLD_DIR=$(brew --prefix lld)/lib`.

There is no release for other systems, like Linux on ARM. The v0.3.0 tag is the last one with a compiler in C next
to the Nili one, and it needs only clang and LLVM: build Nili there once, then build newer ones with it.

## Status

The compiler is written in Nili and builds itself: a released Nili builds a first compiler from the sources, and
that one builds `build/nili`. `make test` checks that `build/nili` builds exactly the same program again. LLVM makes
the machine code and its linker, LLD, puts programs together. The runtime that goes into every program is Nili too,
on top of the C library of the system.
