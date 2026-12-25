# Building Nili

You need clang, LLVM 23 and the LLD 23 libraries:

- **Linux:** from your package manager, `liblld-23-dev` on Debian and Ubuntu, `lld` on Arch.
- **macOS:** `brew install llvm lld`, then tell make where they are:
  `make LLVM_CONFIG=$(brew --prefix llvm)/bin/llvm-config LLD_DIR=$(brew --prefix lld)/lib`
- **Windows:** in an [MSYS2](https://www.msys2.org) CLANG64 shell,
  `pacman -S make mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-lld mingw-w64-clang-x86_64-llvm`

```
make            # build/nili
make test       # what the compiler says about small files, programs that run, the book, and nili building itself
```

## The first compiler

The compiler is written in Nili, so it takes a Nili to build it. The first `make` downloads a released one, which
[boot.sh](../boot.sh) names together with its checksum. To use your own, pass `make NILI=/path/to/nili`.

That one builds a first compiler from the sources, and the first compiler builds `build/nili`. `make test` checks
that `build/nili` builds exactly the same program again. LLVM makes the machine code and its linker, LLD, puts
programs together. The runtime that goes into every program is Nili too, on top of the C library of the system.

Changing the LLVM toolchain, LLD link flags or bootstrap compiler rebuilds the affected stages without `make clean`.
`make LLVM_LINK=--link-static` requires the LLVM static development archives; it fails if they are absent.

There is no release for other systems, like Macs with an Intel cpu. The v0.3.0 tag is the last one with a compiler in C next
to the Nili one, and it needs only clang and LLVM: build Nili there once, then build newer ones with it.

## The compiler in the browser

`make web` builds `build/web/nili.wasm`, the whole compiler as WebAssembly, and tests it with Node. It makes `.wasm`
files instead of programs for your system, and [web/nili.mjs](../web/nili.mjs) runs both. LLVM is not part of it:
[web/llvm.nili](../web/llvm.nili) has the same functions and writes WebAssembly without optimizing much, so programs
run slower than a normal build. There are no processes, sockets or `asm`, files live in memory, and a thread runs to
its end where it is started.

## Programs that use C

A C compiler is only used for a program that links C libraries or objects of its own: `cc` on Linux and macOS,
`clang` of an MSYS2 CLANG64 shell on Windows. v0.3.0 and older need it for every program.

## Programs on Windows

A program gets `.exe` at the end of its name. It only needs Windows itself to run, reads its arguments and file
names as UTF-8, and writes its output byte for byte, with `\n` and not `\r\n`.
