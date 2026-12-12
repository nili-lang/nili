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
- **ikwid.** Calling C and reading raw memory need an explicit `ikwid { }`, short for "I know what I'm doing".
  Every unchecked line in a program is easy to find.
- **Errors.** Most errors come with a `help:` line that says how to fix them.
- **Kernels.** `nili build --freestanding` makes an object with no libc for x86_64, aarch64 or riscv64.
  `String`, `Vec` and `Map` still work there. Raw pointers, bit operators, packed structs, aligned variables,
  inline assembly and `extern func` entry points are there for the code that talks to hardware.

[docs/why.md](docs/why.md) explains the ideas, and [docs/language.md](docs/language.md) is the full language.

## Install

Download the archive for your system from the [releases](https://github.com/nili-lang/nili/releases) and put
`nili` on your `PATH`. Building a program also needs a C compiler, which links the result:

| system | archive | C compiler |
|---|---|---|
| Linux | `nili-vX-linux-x86_64.tar.gz` | `cc`, from gcc or clang |
| macOS | `nili-vX-macos-arm64.tar.gz` | `cc`, from `xcode-select --install` |
| Windows | `nili-vX-windows-x86_64.zip` | `clang` of an [MSYS2](https://www.msys2.org) CLANG64 shell: `pacman -S mingw-w64-clang-x86_64-clang` |

```
nili build hello.nili -o hello
./hello
```

On Windows the program gets `.exe` at the end of its name. It only needs Windows itself to run, reads its
arguments and file names as UTF-8, and writes its output byte for byte, with `\n` and not `\r\n`.

## Build from source

You need clang and LLVM 23: from your package manager on Linux, `brew install llvm` on macOS, and on Windows
`pacman -S make mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-lld mingw-w64-clang-x86_64-llvm` in an MSYS2
CLANG64 shell.

```
make            # build/nili
make test       # unit tests, run tests, and the compiler written in nili checked against this one
```

On macOS, pass Homebrew's tools: `make CC=$(brew --prefix llvm)/bin/clang LLVM_CONFIG=$(brew --prefix llvm)/bin/llvm-config`.

## Status

The compiler is written in C. Its rewrite in Nili grows next to it, one stage at a time. It sits in the same
folders, like `src/lexer/lexer.c` and `src/lexer/lexer.nili`. Each stage is tested against the C compiler on
every file in the repository.

| stage | Nili version |
|---|---|
| lexer, parser, checker (`-t`, `-p`, `-c`) | done, identical output |
| ir (`-i`) | next |
| code generation through the LLVM C API | planned |
| bootstrap, the compiler builds itself | planned |
