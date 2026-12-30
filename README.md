<p align="center">
  <a href="https://www.nili-lang.org"><img src="docs/logo/hero.svg" width="100%" alt="Nili. Memory safe, with no garbage collector and no lifetimes to write. A blue seal bobs in the waves next to the name."></a>
</p>

<p align="center">
  <a href="https://www.nili-lang.org/play"><b>Try it in your browser</b></a> &nbsp;&nbsp;&nbsp;
  <a href="https://www.nili-lang.org/book"><b>Book</b></a> &nbsp;&nbsp;&nbsp;
  <a href="https://www.nili-lang.org/docs"><b>Guide</b></a> &nbsp;&nbsp;&nbsp;
  <a href="https://www.nili-lang.org/packages"><b>Packages</b></a> &nbsp;&nbsp;&nbsp;
  <a href="https://www.nili-lang.org/discord"><b>Discord</b></a>
</p>

<p align="center">
  <a href="https://github.com/nili-lang/nili/releases/latest"><img src="https://img.shields.io/github/v/release/nili-lang/nili?style=flat-square&label=release&labelColor=12163a&color=4a63e0" alt="Latest release"></a>
  <a href="https://github.com/nili-lang/nili/actions/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/nili-lang/nili/ci.yml?branch=main&style=flat-square&label=tests&labelColor=12163a" alt="Tests on main"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-4a63e0?style=flat-square&labelColor=12163a" alt="MIT license"></a>
</p>

Nili is a small, statically typed language that compiles to native code. Its compiler is written in Nili.

Install it on Linux and macOS:

```sh
curl -fsSL https://www.nili-lang.org/install.sh | sh
```

On Windows, in PowerShell:

```powershell
irm https://www.nili-lang.org/install.ps1 | iex
```

Then `nili new hello` makes your first project, and `nili run` in it runs it.

## When it fails, it never happened

Ada gets the money first, then `take` finds out that Linus doesn't have it. The error leaves the `undo` block, and
everything the block changed goes back.

```go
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

<details>
<summary>The rest of the program</summary>

```go
struct Account { owner: String, balance: int }

func take(from: &mut Account, amount: int) -> Result[int, String] {
    if from.balance < amount { return Err(f"{from.owner} is short"); }
    from.balance -= amount;
    return Ok(amount);
}
```

</details>

## Fast

About as fast as Rust: ahead in some programs, behind in others.

<p align="center">
  <img src="docs/logo/speed.svg" width="100%" alt="Milliseconds for ten programs in Nili, Rust and C. Many small allocations: 496, 1853, 1623. Growing a list: 82, 107, 83. A hash map: 163, 195, 159. Building text: 90, 95, 231. Multiplying matrices: 29, 31, 33. Moving planets: 229, 239, 347. Calling itself: 27, 26, 14. Sorting numbers: 64, 58, 224. Adding up a list: 94, 86, 60. Finding primes: 86, 73, 75.">
</p>

## And light

The most memory each program had at once. All but the file hold a million of something.

<p align="center">
  <img src="docs/logo/memory.svg" width="100%" alt="Megabytes for six programs in Nili, Rust, C++, Node and Python. Numbers in a list: 10, 10, 13, 78, 48. Numbers in a set: 18, 30, 45, 87, 77. A map of numbers: 34, 54, 45, 103, 113. Lines of a 19 MB file: 21, 21, 22, 116, 68. Short texts in a list: 41, 56, 37, 103, 64. A map with text keys: 97, 129, 76, 131, 116.">
</p>

<sub>Medians of the compiler on <code>main</code>, on a Ryzen 5 3600 with Linux, against <code>rustc -C opt-level=3</code>,
<code>gcc -O2</code>, Node and Python. The programs are in <a href="bench">bench</a>, with three more for memory.
<code>python3 bench/run.py</code> and <code>python3 bench/memory.py</code> measure them on your machine.</sub>

## Safe, without the ceremony

Every value that owns memory has one owner, and passing it on moves it. A reference can't
outlive what it looks at, and it never goes into a struct or a list. That is the whole rule, so there are no
lifetimes to write, and the compiler can say what to do instead:

```
moved.nili:4:11: error: use of moved value 's'
 4 |     print(s, t);
   |           ^
   = help: it was moved away before, give it a new value first or lend it with & where it moved
```

Threads can't race either. A program where two of them could touch the same variable doesn't compile:

```
race.nili:5:35: error: this changes 'total', but thread.each runs the function on several threads at once
 5 |     thread.each(4, func(i: int) { total += i; });
   |                                   ^
   = help: give back what each one works out with thread.map instead, and put it together after
```

## Crash once, look twice

Record a program, and when it panics you can run it again on the same arguments, input, files, environment and clock.
Here `words.txt` was already gone the second time:

```console
$ NILI_RECORD=crash.rec ./app
panic at app.nili:3:16: index 3 out of bounds for length 2

$ rm words.txt
$ nili replay crash.rec app.nili
panic at app.nili:3:16: index 3 out of bounds for length 2
```

## Know what a program can reach

`nili caps` lists whether a program can get to files, the network, other programs or unchecked code, and through which
call. `--deny` turns that into a check that fails, for when a dependency starts to do more than it should.

```console
$ nili caps --deny network fetch.nili
fetch.nili reaches outside the program through
  network      main -> http.get, fetch.nili:4:16  DENIED
and no files, programs, environment, unchecked
1 of them denied
```

## One command for everything

| Command | What it does |
| :-- | :-- |
| `nili run` | builds the project and runs it, or a single file |
| `nili build` | makes a program to keep, for another system with `--target windows`, `macos`, `linux` or `linux-arm`, a library for C and Python with `--lib`, or a kernel object with `--freestanding` |
| `nili test` | runs the `test_` functions |
| `nili fmt` | formats a file |
| `nili add` | fetches a [package](https://www.nili-lang.org/packages), `nili update` and `nili remove` do the rest |
| `nili install` | builds a program from a git repo and puts it where your shell finds it |
| `nili lsp` | helps your editor, the [VS Code extension](https://marketplace.visualstudio.com/items?itemName=nili-lang.nili) brings it along |
| `nili skill` | teaches the coding agent in your project to write Nili |
| `nili mcp` | gives the agent the compiler as an [MCP](https://modelcontextprotocol.io) server |

It is one file and needs no C compiler. There are releases for Linux on x86_64 and ARM, Windows on x86_64 and Macs with
Apple silicon. The install command also updates it, and the [install page](https://www.nili-lang.org/install) has the rest.

For programs with windows, buttons and charts there is [sealkit](https://github.com/nili-lang/sealkit), a package on SDL3.

## Build it yourself

With clang, LLVM 23 and LLD 23, `make` builds the compiler with the last release of itself, and `make test` checks it.
[docs/building.md](docs/building.md) has the packages for each system.

Bug reports, ideas and code are welcome, [CONTRIBUTING.md](CONTRIBUTING.md) says how. Nili is under the
[MIT license](LICENSE), and [Why Nili](https://www.nili-lang.org/docs/why) tells what it is for and what it is not.
