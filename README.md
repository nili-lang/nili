<p align="center">
  <a href="https://www.nili-lang.org">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/logo/banner-dark.png">
      <img src="docs/logo/banner.png" alt="Nili: memory safety from a single rule. A blue seal floats in the water.">
    </picture>
  </a>
</p>

<h1 align="center">Nili</h1>

<p align="center">
  A small, statically typed language that compiles to fast native code.<br>
  Memory safe, with no garbage collector and no lifetimes to write.
</p>

<p align="center">
  <a href="https://github.com/nili-lang/nili/releases/latest"><img src="https://img.shields.io/github/v/release/nili-lang/nili?style=flat-square&label=release&labelColor=12163a&color=4a63e0" alt="Latest release"></a>
  <a href="https://github.com/nili-lang/nili/actions/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/nili-lang/nili/ci.yml?branch=main&style=flat-square&label=tests&labelColor=12163a" alt="Tests on main"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-4a63e0?style=flat-square&labelColor=12163a" alt="MIT license"></a>
</p>

<p align="center">
  <a href="https://www.nili-lang.org"><b>Website</b></a> &nbsp;&nbsp;
  <a href="https://www.nili-lang.org/book"><b>Book</b></a> &nbsp;&nbsp;
  <a href="https://www.nili-lang.org/docs"><b>Language guide</b></a> &nbsp;&nbsp;
  <a href="https://www.nili-lang.org/docs/why"><b>Why Nili</b></a> &nbsp;&nbsp;
  <a href="https://www.nili-lang.org/discord"><b>Discord</b></a>
</p>

## Install

Linux and macOS:

```sh
curl -fsSL https://www.nili-lang.org/install.sh | sh
```

Windows, in PowerShell:

```powershell
irm https://www.nili-lang.org/install.ps1 | iex
```

Then make a project and run it:

```sh
nili new hello
cd hello
nili run
```

Nili is one file and needs no C compiler. There are releases for Linux on x86_64 and ARM, Windows on x86_64 and Macs with
Apple silicon. The same command updates it, and the [install page](https://www.nili-lang.org/install) has the rest.

For VS Code there is an [extension](https://marketplace.visualstudio.com/items?itemName=nili-lang.nili) with colors, errors as
you type and a run button. Search for `nili` in the extensions.

## When it fails, it never happened

```go
struct Account { owner: String, balance: int }

func take(a: &mut Account, amount: int) -> Result[int, String] {
    if a.balance < amount { return Err(f"{a.owner} is short"); }
    a.balance -= amount;
    return Ok(amount);
}

func send(from: &mut Account, to: &mut Account, amount: int) -> Result[int, String] {
    undo {
        to.balance += amount;
        take(from, amount)?;
    }
    return Ok(amount);
}

func main() {
    mut ada = Account { owner: String.from("ada"), balance: 100 };
    mut linus = Account { owner: String.from("linus"), balance: 5 };
    print(send(&mut linus, &mut ada, 50));
    print(ada.balance, linus.balance);
}
```

```
Err("linus is short")
100 5
```

Ada already had the money when `take` failed. The error left the `undo` block, so it went back.

## What it is like

**One owner, no annotations.** Every value that owns memory has one owner, and passing it on moves it. A reference
only lives for the call it is passed to, so the checker looks at one call at a time and you never write a lifetime.

**Errors that help.** The compiler says what is wrong and, most of the time, how to fix it:

```
moved.nili:4:11: error: use of moved value 's'
 4 |     print(s, t);
   |           ^
   = help: it was moved away before, give it a new value first or lend it with & where it moved
```

**Threads that can't race.** `thread.map` spreads work over the cores. A program where two threads could touch the
same variable doesn't compile.

**Crashes you can run again.** Run a program with `NILI_RECORD=crash.rec`, and if it panics,
`nili replay crash.rec app.nili` runs it on the same arguments, input, files, environment and clock.

**No surprises from dependencies.** `nili caps app.nili` lists whether a program can reach files, the network, other
programs or unchecked code, and through which calls. `--deny network` makes that a check that fails.

**Down to the hardware.** `nili build --freestanding` makes kernel objects for x86_64, aarch64 and riscv64. C and
raw memory need an `ikwid { }` block, short for "I know what I'm doing", so every unchecked line is easy to find.

## Speed

Nili is about as fast as Rust: ahead in some programs, behind in others.

<p align="center">
  <img src="docs/logo/speed.png" width="760" alt="Milliseconds for ten programs in Nili, Rust and C. Many small allocations: 496, 1853, 1623. Growing a list: 82, 107, 83. A hash map: 163, 195, 159. Building text: 90, 95, 231. Multiplying matrices: 29, 31, 33. Moving planets: 229, 239, 347. Calling itself: 27, 26, 14. Sorting numbers: 64, 58, 224. Adding up a list: 94, 86, 60. Finding primes: 86, 73, 75.">
</p>

Median times of the compiler on `main`, on a Ryzen 5 3600 with Linux, against `rustc -C opt-level=3` and `gcc -O2`.
The programs are in [bench](bench), and `python3 bench/run.py` measures them on your machine.

## The tools

Everything is in the one `nili` command.

| Command | What it does |
| :-- | :-- |
| `nili new hello` | makes a project with a `nili.toml` |
| `nili run` | builds and runs it, or a single file with `nili run hello.nili` |
| `nili build` | makes a program to keep |
| `nili test` | runs the `test_` functions, add a name to run some |
| `nili fmt hello.nili` | formats a file |
| `nili add` | fetches [packages](https://github.com/nili-lang/packages) from git |
| `nili lsp` | is the language server for your editor |

## With coding agents

`nili skill` teaches the agent in your project to use Nili. It works with Codex, OpenCode, Cursor, Gemini CLI,
Copilot and Claude Code. `nili new app` starts a project that has it, and for Claude Code also checks every file
right after it is changed.

`nili mcp` is a [Model Context Protocol](https://modelcontextprotocol.io) server, `nili check --json` gives
errors a program can read, and `nili docs` prints the whole language on a few [pages](docs/llms.txt).

## Build from source

The compiler is written in Nili and builds itself. You need clang, LLVM 23 and LLD 23:

```
make
make test
```

[docs/building.md](docs/building.md) has the packages for each system and how the first compiler gets there.

## Contributing

Bug reports, ideas and code are welcome, [CONTRIBUTING.md](CONTRIBUTING.md) says how. Nili is under the
[MIT license](LICENSE).
