<a href="https://www.nili-lang.org"><img src="docs/logo/banner.png" alt="Nili: memory safety from a single rule. A blue seal floats in the water."></a>

# Nili

Nili is a small, statically typed language that compiles to native code. It is memory safe without a garbage
collector and without lifetimes, because a reference only lives for the call it is passed to.

[Website](https://www.nili-lang.org) | [Install](https://www.nili-lang.org/install) |
[Book](https://www.nili-lang.org/book) | [Language guide](https://www.nili-lang.org/docs) |
[Why Nili](https://www.nili-lang.org/docs/why)

```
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

**One owner, no annotations.** Every value that owns memory has one owner, and passing it on moves it. References
are only arguments, so the checker looks at one call at a time and you never write a lifetime.

**Threads that can't race.** `thread.map` spreads work over the cores. A program where two threads could touch the
same variable doesn't compile.

**Errors that help.** The compiler says what is wrong and, most of the time, how to fix it:

```
moved.nili:4:11: error: use of moved value 's'
 4 |     print(s, t);
   |           ^
   = help: it was moved away before, give it a new value first or lend it with & where it moved
```

**Crashes you can run again.** Run a program with `NILI_RECORD=crash.rec`, and if it panics,
`nili replay crash.rec app.nili` runs it on the same arguments, input, files, environment and clock.

**No surprises from dependencies.** `nili caps app.nili` lists whether a program can reach files, the network, other
programs or unchecked code, and through which calls. `--deny network` makes that a check that fails.

**Down to the hardware.** `nili build --freestanding` makes kernel objects for x86_64, aarch64 and riscv64. C and
raw memory need an `ikwid { }` block, short for "I know what I'm doing", so every unchecked line is easy to find.

## Install

Get the archive for Linux (x86_64), macOS (Apple silicon) or Windows (x86_64) from the
[releases](https://github.com/nili-lang/nili/releases/latest) and put `nili` on your `PATH`. It is one file and
needs no C compiler. The [install page](https://www.nili-lang.org/install) has a command to copy.

```
nili run hello.nili               # build and run
nili build hello.nili -o hello    # a program to keep
nili test hello.nili              # run its test_ functions, add a name to run some
nili fmt hello.nili               # format it
```

`nili new hello` makes a project with a `nili.toml`. Inside it `nili run`, `nili build` and `nili test` need no file.

The language server is `nili lsp`, and `nili add` fetches [packages](https://github.com/nili-lang/packages) from git.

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
