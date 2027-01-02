# The Nili language

This is the language as the compiler accepts it today. [why.md](why.md) explains the ideas behind it,
[the book](book/README.md) teaches it step by step, and this page lists the rules.

## Programs and files

A program is a main file plus the files it imports. Running it calls `func main()`, or `func main() -> int`,
whose result becomes the exit code. That result must be in `0..255`.

Statements at the top of a file run before `main` in the order they are written. This is how globals get their
values.

```
import geometry.shapes;        // finds geometry/shapes.nili next to the main file
import geometry.shapes as g;   // the same, called g here

func main() {
    print(shapes.area(2.0));
}
```

Imports are always found relative to the main file's directory. A module is named after the last part of its
path. Another file can only use what a module marks `pub`: functions, structs, enums and global variables, written
as `module.name`. An imported file can only declare things. It can hold functions, structs, enums, impls,
variables and imports, but no other statements.

### Projects

A project is a directory with a `nili.toml`. `nili new name` makes one:

```toml
name = "dive"
version = "1.0.0"
main = "main.nili"
link = ["-lm"]

[packages]
colors = { url = "https://github.com/someone/colors", version = "v1.2.0" }
```

Everything in it can be left out. `name` is what the program is called, letters, digits, `_` and `-`. `main` is the
file it starts in, `main.nili` when not given. `link` holds link inputs like those of `nili build`, and a path in it
starts at the project. Any other key is an error. Only the toml shown here is read: texts in `"` or `'`, one list,
and a package on one line.

Without a file, these work on the project of the directory you are in or the nearest one above:

```
nili run                 # runs it
nili run -- fast 3       # with arguments
nili build -O3           # builds it into build/dive next to nili.toml, -o puts it elsewhere
nili test                # the tests of main, of what it imports, and of tests.nili next to main
nili test speed          # only those with speed in their name
nili check
```

A directory with a `main.nili` and no `nili.toml` works the same way, its program is `build/main`. With a file,
the commands use that file. When it is inside a project, its imports are found from the directory of `main`, and the
packages and `link` of the project count for it too.

### Packages

Packages come from git, each at a tag or branch. `nili search [word]` shows those of
[nili-lang/packages](https://github.com/nili-lang/packages), and `nili add colors` puts one into `nili.toml` and
fetches it, with the packages it needs. It makes the file when there is none.

| Command | What it does |
| :-- | :-- |
| `nili add colors` | the version on the list. again for a newer one |
| `nili add colors@v1.2.0` | that version, or a branch |
| `nili add https://github.com/someone/colors` | one that is not on the list, at its highest tag like `v1.2.0`. `v2.0.0-rc1` is only taken when you name it |
| `nili add ../colors` | the directory next to this one, see below |
| `nili remove colors` | takes it out again, and with it what only that package needed |
| `nili update [colors]` | newer versions of all of them, or of one. `--check` only says which there are |
| `nili tree` | which package needs which |
| `nili get` | fetches what is in `nili.toml`, after a clone or a change by hand |

When something goes wrong, `nili.toml` and `nili.lock` stay as they were.

The list has a file for each package, `packages/colors.toml`, with the version somebody looked at and the commit it
was. `nili add colors` takes that version and refuses it when its tag is another commit by now.

`nili.toml` has what the program asks for. `nili.lock` has every package of it, also what those need themselves, with
the version and the commit each tag was. Keep both files in git: everybody gets the same code, and when a tag later points
somewhere else, `nili get` refuses it and says so. The code itself is in the cache (`~/.cache/nili/pkg`), once for all
programs. A build never goes to the network, and stops when a file of a package in the cache was changed.

`import colors.palette;` is `palette.nili` in the package, and inside the package its own
imports are found from its own top directory. `import colors;` is `colors.nili` in the package `colors`, so a
package of one module needs its name only once. A package wins over a directory of the same name next to the main
file, but a file `colors.nili` there wins over `import colors;`. A package that is only there because another one needs it
can't be imported by the program, add it first.

A program has one version of each package: the oldest one that is new enough for `nili.toml` and for every package that
needs it. So nothing gets newer only because time went by, `nili update` does that. A version is new enough for another one
with the same first number, before `1.0.0` with the same second one. When two packages can't agree, `nili add` says so and
changes nothing. Adding the version you want yourself decides it, with a warning for whoever wanted another one.

To work on a package and a program that uses it at the same time, `nili add ../colors` takes the package from its
directory, as it is right now:

```toml
colors = { url = "https://github.com/someone/colors", version = "v1.2.0", path = "../colors" }
```

The version is only there for the way back, `nili add colors@v1.2.0` takes the `path` out again. Whoever uses your package
gets the version and never the `path`.

The C libraries a package names in its `link`, like `-lSDL3`, are linked into your program too. Everything else in there is
not, so when a library is in a folder of its own, put its `-L` into the `link` of your program.

### Several projects in one repo

A server, a client and the code both use can live in one repo, each a project with a `nili.toml` of its own. One more
`nili.toml` above them lists their directories, and the packages for all of them:

```toml
projects = ["server", "client", "libs/shared"]

[packages]
colors = { url = "https://github.com/someone/colors", version = "v1.2.0" }
```

- The projects import each other by the name of the directory: `import shared.text;` is `text.nili` in `libs/shared`, and
  inside `shared` its own imports are found from its own directory. No version is needed, it is the code next door.
- There is one `nili.lock`, next to the list, so all of them are built with the same version of every package. `nili add`
  and `nili get` work on that list from anywhere in the repo. A `[packages]` in one of the projects is an error.
- In the directory of the list, `nili check`, `nili test` and `nili build` without a file do all projects. In a project
  they do that one. `nili run` needs one to run, so go into it or name its file.
- A project without a `main.nili` is a library: its files are checked and tested, and there is nothing to build.
- What a project has in its `link` counts for every program that imports something of it.
- This `nili.toml` has nothing else in it. A project that is not listed is on its own.

Older projects have a `nili.pkg` instead, a line `name url tag` each. It is still read, only next to the file that
is built, and `nili add` keeps using it. A project can't have both.

### Programs

`nili install nili-dive` fetches a program from the list, builds it and puts it into `~/.local/bin`, or
`%LOCALAPPDATA%\Programs\nili` on Windows, where the installer puts `nili` itself. `NILI_INSTALL` is another directory for both.
A url works too, with or without `@version`, and so does the directory of a program, `nili install .`.

It says what the program can reach outside itself, like `nili caps`. The program is called like the `name` in its
`nili.toml`, starts in its `main`, and has its packages at the versions in its `nili.lock`. A file of that name that is there
already stays, unless you say `--force`.

`nili install` without a name lists what it put there, `nili install --update` brings all of it to the newest version, and
`nili uninstall nili-dive` takes it away.

### Your own package

Put the `.nili` files at the top of a public git repo, with a license, and tag a version like `v0.1.0`. Then, in the repo:

```sh
nili publish "Named colors and palettes for the terminal"
```

It checks what the list checks: that everything is in a commit and the tag is where others can get it, that every module has
no errors, and that there is a license. Then it shows the file for the list, asks, and opens the pull request through
[gh](https://cli.github.com). Without `gh` it gives you a page to send it from. For the next version tag it, push the tag and
say `nili publish` again. `--dry-run` only checks. The package is called like the `name` in `nili.toml`, or like the repo,
`--name` is another one. A program with a `main.nili` can be on the list too.

A list of your own is a git repo with the same `packages` directory, set `NILI_PACKAGES` to its url.

## Lexical structure

A raw NUL byte is not permitted in source, even in a comment. Use `\0` to write it in a literal.
The parser limits recursive syntax to 256 active nesting frames; nested expressions, types and statements share
that budget. An expression tree may also have at most 256 nodes on any path, including left-associative
operator or postfix chains.
Exceeding either limit is a source error. A run of comments does not count as nesting.

- **Comments.** `//` starts a comment that runs to the end of the line. `/* */` can start and end anywhere and can
  have others inside it.
- **Names.** Letters, digits and `_`, not starting with a digit.
- **Keywords.** `func ikwid mut if else return true false while break continue for in struct impl enum match
  defer import pub extern int uint float str bool char`.
- **Integers.** `42`, `1_000_000`, `0x1f`, `0b1010`, `0o17`.
- **Floats.** `2.5`, `1e9`, `1.5e-3`.
- **Chars.** `'a'`. Escapes are `\n \t \r \0 \' \" \\`, `\x1b` for an ASCII byte from `\x00` to `\x7f`, and
  `\u{1f600}`, which takes one to six hex digits.
- **Strings.** `"text"`, with the same escapes. `r"C:\new"` has none, every `\` is a `\`.
- **Text over several lines.** `"""` starts and ends text that can have quotes in it. When nothing follows the first
  `"""` on its line, the text starts on the next one. The spaces that all lines and the closing `"""` begin with are
  left out, and so is the line break before a closing `"""` on its own line. `r"""` and `f"""` work too:

  ```
  help = """
      usage: tool [options]
        --all   "everything"
      """;
  ```
- **Format strings.** `f"{name} is {age} years old"` is a new `String`. Between braces goes any expression
  that is text, a number, a `bool` or a `char`, which goes in like `to_string` makes it. `{{` and `}}` are the
  braces themselves. After a `:` comes how the value looks, `[<>^][+][#][0][width][.precision][x X b o]`:
  `{x:.2}` has two digits after the point, `{n:5}` takes at least 5 chars, `{n:05}` pads with zeros,
  `{s:<8}`, `{s:>8}` and `{s:^8}` put text on the left, right or middle, and `{n:x}`, `{n:X}`, `{n:b}` and
  `{n:o}` write integers in base 16, 2 or 8. Numbers go on the right and text on the left unless the spec
  says otherwise. `{n:+}` writes a `+` in front of a number that is not negative, `{n:#x}`, `{n:#b}` and `{n:#o}` the
  `0x`, `0b` or `0o`. A width or precision can be worked out, in braces of its own: `{s:{width}}`, `{x:.{digits}}`.

## Types

| type | what it is |
|---|---|
| `int`, `uint`, `float` | 64 bit signed, unsigned and floating point |
| `i8 i16 i32 u8 u16 u32 f32`, and `i64 u64 f64` | sized numbers, `i64` `u64` `f64` are `int` `uint` `float` |
| `i128 u128` | 128 bit numbers, for sums and products that outgrow `int`. C functions and the `atomic_` methods don't take them |
| `bool`, `char` | `true`/`false`, and a unicode code point |
| `str` | a read only view of text, like a string literal |
| `String` | owned, growable text |
| `[T; n]` | an array of `n` items |
| `[]T` | a read only view into an array or a `Vec` |
| `Vec[T]` | an owned, growable list |
| `Map[K, V]` | an owned hash map, see below for what can be a key |
| `Box[T]` | an owned value on the heap, recursive types go through one |
| `Option[T]`, `Result[T, E]` | `None`/`Some(x)` and `Ok(x)`/`Err(e)` |
| `&T`, `&mut T` | a reference, written only as the type of a parameter or a result |
| `(T, U)` | a tuple, two or more values together, also as a result: `-> (int, int)` |
| `*T` | a raw pointer, only for talking to C |

Numbers never convert by themselves. To convert, call the target type like a function: `int(x)`, `float(n)`,
`u8(c)`, `char(65)`. Converting to `char` checks the value while the program runs.

The parts of a tuple are `t.0`, `t.1` and on, or get names all at once: `let (a, b) = t;`, with a type after
it when that is not clear, `let (a, b): (int, u8) = t;`. Tuples with the same types in them are the same type. They
compare with `==`, print like they are written, and move and copy like a struct does.

`type Name = T;` at the top of a file gives a type another name. It is the same type, not a new one, so values
go back and forth without a conversion. An alias of a number converts like one, `Id(x)` like `u32(x)`. Aliases
see every struct and enum, and the aliases written before them:

```
type Id = u32;
type Names = Vec[String];
type Lookup = Map[Id, Point];
```

## Variables

```
name = "nili";            // immutable
mut count = 0;            // mutable
limit: uint = 10;         // with a type
count = count + 1;        // assigns, because count is visible and mut
count += 1;               // += -= *= /= %= on numbers, &= |= ^= <<= >>= on integers
const LIMIT = 10;         // the same as LIMIT = 10;, for readers used to c
```

A plain `x = value` assigns when a mutable `x` is visible. Otherwise it declares a new immutable `x`. If an
immutable `x` is already visible, it is an error. A function can never be assigned, so a function `x` is hidden
by the new variable for the rest of its block. Every variable needs a value when it is declared.

Array items, call arguments and struct fields may end with a comma, so a long table can keep one item a line.

The length of an array is a number, a global that never changes, from another file too, or a sum of those with
`+ - * / % << >>`. It has to be known while compiling, so a local variable or a call can't be in it:

```
WIDTH = 80;
HEIGHT = 25;
mut screen = [0; WIDTH * HEIGHT];
struct Line { cells: [u16; WIDTH] }
```

A variable with a type can ask for an alignment in bytes, a power of two. Page tables and stacks need this:

```
mut page_table: [u64; 512] align(4096) = [0; 512];
```

A global can also ask for a section of the object file, after `align` if it has both:

```
mut early_stack: [u8; 16384] align(16) section(".bss.early") = [0; 16384];
extern mut request: u64 section(".requests") = 5;
```

Without it, a global that starts as zeros is in `.bss` and takes no room in the file, and one that starts as anything
else is in `.data`. A section named `.bss` or `.bss.something` can only hold zeros. One that only a linker script or
a boot loader looks at has to be `extern mut`, or the optimizer drops it as unused. On macOS the name has its segment
too, like `"__DATA,__mine"`.

A `str` can't be changed, its bytes are read only. For text that can, give a `[u8; N]` a string literal. Zeros fill
the rest, and a text with more than `N` bytes is an error. It ends with a zero byte only when there is room for one:

```
mut name: [u8; 16] = "nili";
name[0] = 78;
```

## Functions

```
func add(a: int, b: int) -> int {
    return a + b;
}
```

A function that returns a value must end every path in a `return`, a `panic`, an `os.exit` or a
`while true` that no `break` leaves.
Parameters can't be assigned to. Functions can be called before the place where they are written.

A parameter can have a default value, and an argument can say which parameter it is for. The ones with a name come
last. They are worked out in the order of the parameters:

```
func connect(host: str, port: int = 80, tries: int = 3) { ... }
connect("example.com", tries: 5);
```

A default value is worked out new for each call that needs it. It can use what its file has, but not the other
parameters. Calls through a function value give every argument in order.

The last parameter can be `...T`. It takes the rest of the arguments, zero or more, as a `[]T`:

```
func sum(xs: ...int) -> int { ... }
sum(1, 2, 3);
```

An array also goes where a `[]T` is wanted, as a view of all of it, like `sum_all([1, 2, 3])`.

Generic functions take type parameters in brackets. The types come from the arguments, or from where the
result goes:

```
func first[T](items: &Vec[T]) -> T { return items[0]; }
```

A function's name is a value of its function type, `func(int, str) -> bool`, or `func(int)` when it gives back
nothing. Such a value is called like the function, compares with `==`, and goes into variables, fields, arrays
and arguments. A struct field of a function type is called as `b.on_click(x)` when no method has that name.

```
func apply(f: func(int) -> int, x: int) -> int { return f(x); }
print(apply(double, 5));
```

`func(x: int) -> int { return x * 2; }` written where a value goes is a function without a name. It sees
everything around it: globals, the variables and parameters of the function it is written in, and that
function's type parameters.

One that uses variables from around it is a closure. It reads and changes those variables in place, so it
borrows them, and like a reference it goes into a call, for a `&func(...)` parameter, or stays in a variable:

```
func each(n: int, f: &func(int)) { for i in 0..n { f(i); } }

mut total = 0;
each(5, func(i: int) { total += i; });     // total is 10

add = func(x: int) { total += x; };
add(1);
each(3, add);                              // total is 14
```

Such a variable has no `mut` and is good as long as what the func uses stays as it is: after `total` is read or changed
somewhere else, `add` can't be called anymore. One that only reads can be called while others read too.

A `&func` parameter also takes a plain function or func value, so the callee doesn't care which it gets.
A closure can't move what it uses away, and a call can't also lend a variable it changes with `&mut`.

`box(func...)` makes one that keeps what it uses, a `Box[func(...)]`. It can be given back, go into a field, a `Vec` or a
variable, and be sent to another thread:

```
func adder(n: int) -> Box[func(int) -> int] {
    return box(func(x: int) -> int { return x + n; });
}

struct Button { on_click: Box[func(int)] }

add = adder(5);
print(add(1));                             // 6
b = Button { on_click: box(func(n: int) { print("clicked", n); }) };
b.on_click(2);
```

What owns memory is moved into the box, a number is copied, and a reference can't go in. The func only looks at what it
keeps: something that changes sits in a `thread.mutex`. A boxed func is called like any other and lent with `&f` to a
`&func` parameter. It can't be copied or compared. A plain function goes in too, `box(double)`.

Generic, extern and builtin functions are not values. A `String` given for a `str` parameter of a function
value is not lent to it, since nothing says whether it keeps it.

## Structs, enums and methods

```
struct Point { x: float, y: float }

enum Shape {
    Circle(float),
    Rect(float, float),
    Empty,
}

impl Point {
    func origin() -> Point { return Point { x: 0.0, y: 0.0 }; }     // Point.origin()
    func len(&self) -> float { return self.x + self.y; }            // reads the point
    func scale(mut self, by: float) { self.x *= by; self.y *= by; } // changes it in place
    func into_x(self) -> float { return self.x; }                    // takes the point
}

p = Point { x: 1.0, y: 2.0 };
s = Shape.Circle(1.0);
e = Shape.Empty;
```

- A struct literal has to give every field. A field with a default value, like `size: int = 12`, can be left out.
- `private n: int` in a struct is a field that only its own file can use. Other files can't read it, write it, name
  it in a pattern or make the struct with a literal unless the field has a default value. `print` leaves it out.
- `P { x, y }` is short for `P { x: x, y: y }`. `P { x: 3, ..p }` takes the fields that are not written from `p`,
  which moves the ones that own memory out of it.
- `&self` lends the value to the method.
- `mut self` changes the caller's variable, so that variable has to be `mut`.
- `self` takes the value, which moves it if it owns memory.

When no variant holds anything, the variants can be given numbers like in C, and `int(e)` gives them.
A variant without a number is one more than the one before it, and the first one is 0:

```
enum Color { Red = 1, Green, Blue = 10 }      // int(Color.Green) is 2
```

`Color(n)` goes the other way. A number that isn't one of the enum's stops the program, like `char(n)` does
for one that isn't a char.

Structs and enums can be generic (`struct Pair[A, B]`, `enum Tree[T]`), and so can their impls
(`impl Pair[A, B]`). A method can have type parameters of its own too, like
`func map[U](&self, f: &func(&T) -> U) -> Box[U]`, found from the call like a generic function's.

A type parameter written `N: int` stands for a number, so a type can have its size in its name:

```
struct Buf[N: int] { items: [u8; N], used: int }

impl Buf[N] {
    func new() -> Buf[N] { return Buf { items: [0; N], used: 0 }; }
    func room(&self) -> int { return N - self.used; }
}

func joined[A: int, B: int](a: [int; A], b: [int; B]) -> [int; A + B] { ... }

b: Buf[256] = Buf.new();
```

`Buf[4]` and `Buf[5]` are two types. The number is worked out while compiling, from numbers, globals that never change,
other such parameters and `+ - * / % << >>`. In the code `N` is an `int` that can't be changed. It is found from the
arguments or from where the result goes, `N` out of a `Buf[N]` or a `[int; N]` but not out of a `Buf[N + 1]`. Traits
take only types.

A field of a box or reference is reached directly. When `b` is a `Box[Point]`, `b.x` means `(*b).x`.

A `packed` struct has no padding between its fields, for layouts the hardware fixes:

```
struct Gdtr packed { limit: u16, base: u64 }     // 10 bytes, not 16
```

It can hold numbers, `bool`, `char`, raw pointers, and arrays and structs of them, and can't be
generic. Its fields may sit on any byte, so they can't be borrowed, sliced or looped over in place, and can't be
reached through a raw pointer. Reading and writing them works as usual.

## Traits

A trait names methods a type promises to have. `impl Trait for Type` gives them, and it has to give every
one with the same types. `Self` in a trait is the type of the impl:

```
trait Shape {
    func area(&self) -> float;
}

impl Shape for Rect {
    func area(&self) -> float { return self.w * self.h; }
}

func total[T: Shape](xs: []T) -> float { ... }     // T: A + B asks for both
```

A generic function only takes a type that implements its bounds, and says which one is missing where it is
called. Structs, enums and impls can have bounds too: `struct Sorted[T: Ord]` is only made for a `T` with an order, and
`impl Show for Pair[A: Show, B]` is only there for pairs whose `a` has a `Show`.

A method with a body in the trait is for the types that don't write their own. `trait B: A` asks every type with a `B`
to have an `A` as well, so the bodies in `B` can call the methods of `A`:

```
trait Loud: Named {
    func shout(&self) -> String { return f"{self.name()}!"; }
}

impl Loud for Dog {}
```

A trait can take types, and `impl` says which. With `T: Into[U]` the compiler finds `U` from the impl:

```
trait Into[T] { func into(&self) -> T; }

impl Into[String] for Rect {
    func into(&self) -> String { return f"{self.w}x{self.h}"; }
}

func convert[T: Into[U], U](x: &T) -> U { return x.into(); }
```

A trait of another file goes by its name alone. When two imported files have one of the same name, say which:
`impl shapes.Shape for Rect`, `[T: shapes.Shape]`.

A type has one impl of a trait, so `Rect` can't have an `Into[int]` as well. Like a generic function, a body in a trait
is checked for each type that uses it.

An impl can be for a type that comes with the language: `impl Double for int`, `impl Double for Vec[int]`, and
`impl Size for Vec[T]` for every `Vec`. A name in the `[ ]` that no type has is a new one, like `T` here. When both
`Vec[int]` and `Vec[T]` fit, the one for `Vec[int]` is used. The traits below can't be written for these types.

Five traits come with the language, and those behind the [operators](#operators):

- `Show`, with `func show(&self) -> String`. `print`, f strings and `to_string` show such a value through it.
  Without it they show it as it is written: `Point { x: 1, y: 2 }`, `Rect(2, 3)`, `Some(4)`, `[1, 2]` for arrays
  and `Vec`, `{"a": 1}` for a `Map`, and a `Box` as what is inside. Text and `char` inside get quotes. Only a
  value that holds a raw pointer or a func can't be shown.
- `Eq`, with `func eq(&self, other: &T) -> bool`. `==` and `!=` call it. Without it, `==` compares every field.
- `Ord`, with `func cmp(&self, other: &T) -> int`, below zero when `self` comes first. `<`, `<=`, `>` and `>=`
  call it.
- `Iter`, with `func next(mut self) -> Option[T]`. `for x in it` takes `it` and calls `next` until it gives
  `None`. A struct literal there goes in parentheses: `for i in (Count { at: 0, end: 3 }) { }`.
- `Drop`, with `func drop(mut self)`, for a struct in the same file. It runs once when a value goes away, before its
  fields do: at the end of the block that owns it, when it is replaced, or when what holds it goes. A struct with a
  `Drop` is owned like a `String` even when its fields are plain numbers. It can't be cloned, `drop` can't be called,
  and its fields can't be moved out. `os.exit` and a panic end the program without it.

Numbers, `char` and text have `Show`, `Eq` and `Ord` already, `bool` has `Show` and `Eq`.

### Operators

`impl Add for V` with a `func add` gives `V` a `+`. `Sub`, `Mul`, `Div` and `Rem` do it for `-`, `*`, `/` and `%`, with
`sub`, `mul`, `div` and `rem`. The method takes `&self` and one more value of any type, and gives back any type:

```
impl Add for V { func add(&self, o: &V) -> V { return V { x: self.x + o.x }; } }
impl Mul for V { func mul(&self, by: float) -> V { return V { x: self.x * by }; } }

c = (a + b) * 2.0;     // nothing is moved, both sides are lent
c += a;                // c = c + a
```

The left side decides, so there is a `v * 2.0` here but no `2.0 * v`.

`impl Index` is for `[ ]`. `x[i]` is `x.at(i)`, a copy, and with a `set` there is `x[i] = v` and `x[i] += v` too:

```
impl Index for Grid {
    func at(&self, p: (int, int)) -> int { return self.cells[p.1 * self.w + p.0]; }
    func set(mut self, p: (int, int), v: int) { self.cells[p.1 * self.w + p.0] = v; }
}

grid[(2, 1)] = 5;
```

### A trait as a type

The name of a trait can be a type too. A `Shape` holds a value of any type with an `impl Shape`, and calling a method
on it calls the one of the type inside:

```
mut shapes: Vec[Shape] = Vec.from([Rect { w: 2.0, h: 3.0 }, Circle { r: 1.0 }]);
for s in shapes { print(s.area()); }

match &shapes[0] {
    Shape.Rect(r) => { print(r.w); }
    _ => {}
}
```

Behind it is an enum with a variant for each of those types, so there is no `box` to write, and a value takes the room
of the biggest one. A `Shape` in one of its own types has to be in a `Vec` or a `Box`, like in any other enum. These
can't be used on a `Shape`:

- methods with `Self` in their types, or without `self`. A function with `[T: Shape]` can.
- types from a generic impl. `impl Shape for Pair[A, B]` does not make a `Pair[int, str]` fit, `impl Shape for
  Pair[int, str]` does.
- a trait with types of its own, like `Into[T]`.

A `&Rect` is not a `&Shape`. A function that only looks at one shape is better with `[T: Shape]`, which takes both.

## Expressions

From loosest to tightest:

| | operators |
|---|---|
| 1 | `\|\|` |
| 2 | `&&` |
| 3 | `==` `!=` |
| 4 | `<` `<=` `>` `>=` |
| 5 | `\|` |
| 6 | `^` |
| 7 | `&` |
| 8 | `<<` `>>` |
| 9 | `+` `-` |
| 10 | `*` `/` `%` |
| 11 | `-x`, `!x`, `~x`, `&x`, `&mut x`, `*x` |
| 12 | calls, `a[i]`, `a[i..j]`, `a.field`, `x?` |

- **Arithmetic.** Both sides must have the same type. Overflow, division by zero and an out of range index
  stop the program (see [Panics](#panics)).
- **Bits.** `&`, `|`, `^`, `<<` and `>>` work on integers of the same type, and `!x` or `~x` flips every bit of an
  integer. They bind tighter than comparisons, so `flags & MASK == 0` tests the masked bits. `>>` keeps the
  sign of a signed integer. Shifting by the width of the type or more stops the program.
- **Counting and turning bits.** Every integer has `x.count_ones()`, `x.leading_zeros()` and `x.trailing_zeros()`, which
  give an `int` and the width of the type for the zeros of a 0, `x.rotate_left(n)` and `x.rotate_right(n)`, where `n` can
  be anything, and `x.swap_bytes()` for the other byte order. A method of your own with one of these names goes first.
- **Comparing with `==`.** Works on numbers, `bool`, `char`, text, pointers, and on structs, enums, arrays,
  `Vec`s and `Box`es made of those, which compare field by field, value by value and item by item. Two enum
  values are equal when they are the same variant with equal values. Two `Map`s are equal when they have the same keys
  with equal values, in any order.
- **Text.** `String` and `str` compare with each other in any mix, `<` and `>` included.
- **Indexes.** An index is an `int` or a `uint`.
- **Slices.** `a[i..j]`, `a[..j]` and `a[i..]` slice an array, a `Vec` or a slice. A slice is lent like a
  reference: it goes into a call, a `for` or a variable, not into a struct or a `Vec`.
- **Copying items.** `a[i..j] = items;` copies an array or a slice over a part of a mutable array or `Vec`, like
  `line[..4] = line[4..8]`. Both sides have to have the same length, or the program stops. They may overlap. The items
  can't own memory.
- **`x?`.** Gives the value inside a `Some` or an `Ok`. On `None` or `Err` it returns that from the current
  function, which has to return an `Option` too, or a `Result`. An error of another type is turned into the
  function's: into a `String` the way `print` shows it, or into the one variant of an enum that holds just that
  type. An `Option` becomes a `Result` with `x.ok_or(error)?`.

## Control flow

```
if x > 0 { ... } else if x < 0 { ... } else { ... }
while running { ... }
do { ... } while again;          // the body runs once before the first test
for i in 0..10 { ... }          // 0 to 9, ..= includes the end
for i in 0..10 step 3 { ... }   // 0 3 6 9
for i in 10..0 step -1 { ... }  // 10 to 1, only a minus right after step counts down
for c in text { ... }           // the chars of a str or String
for item in items { ... }       // an array, slice, Vec or &Vec, owned items are lent
for i, item in items { ... }    // with its index, anything a for goes over but numbers
for key, value in map { ... }   // in no order, owned keys and values are lent
for (name, age) in pairs { ... } // takes each item apart, with any pattern that fits every item. for i, (a, b) in pairs too
for mut item in items { ... }   // item is the place in items: item = x; item.n += 1; item.push(y);
match shape {
    Shape.Circle(r) => { ... }
    Shape.Rect(w, _) => { ... }
    _ => { ... }
}
match c {
    'a' | 'e' | 'i' => { ... }       // | puts several patterns in one arm
    '0'..='9' => { ... }             // a range, .. leaves out its end
    _ => stop(),                     // one thing needs no braces, a , ends it
}
match user {
    User { name, at: P { x: 0, .. }, .. } => { ... }     // fields by name, .. leaves out the rest
    User { mail: Some(m), .. } if m != "" => { ... }     // patterns go inside patterns, if adds a condition
    other => { ... }                                     // a name takes the whole value
}
match words {
    [] => { ... }                                        // a Vec, slice or array with nothing in it
    ["add", what] => { ... }                             // as many items as there are patterns
    [first, .., last] => { ... }                         // .. is for any number of items
    [one, ..others] => { ... }                           // and a name after it is a slice of them
}
if let Some(at) = find(x) { ... } else { ... }      // one pattern, its names only in the first block
while let Some(top) = stack.pop() { ... }           // until the value stops matching
let Some(at) = find(x) else { return; }             // the names stay after it, the else has to leave
let P { x, y } = p;                                 // no else when the pattern takes every value
let [name, age] = line.split(",") else { return; }  // a Vec with owned items is taken apart, so both are Strings
defer cleanup();                // runs when the block ends, however it ends
```

`if`, `if let` and `match` are values too where a value goes. The last thing in a block, an expression without
a `;`, is what it gives, and an arm without braces gives its expression:

```
sign = if x > 0 { 1 } else if x < 0 { -1 } else { 0 };
at = if let Some(i) = find(x) { i } else { return; };
size = match shape {
    Shape.Circle(r) => 3 * r * r,
    Shape.Rect(w, h) => {
        area = w * h;
        area
    }
    _ => panic("no size"),
};
```

Every side gives the same type or leaves with `return`, `break`, `continue` or a panic. So `else` can't be left
out, and a `match` on numbers or text needs a `_`. A reference or slice can't be given. A `str` on one side and a
`String` on another make a `String`, the `str` is copied: `name = if n == 1 { "one" } else { f"{n}" };`.

`if let` and `while let` are a `match` with one pattern and `_`, so they take, lend and drop the value the
same way.

- `break` and `continue` work in `while` and `for`. A loop can have a name for them: `rows: for ... { for ... {
  break rows; } }`.
- The size of a step is worked out once, before the loop. When it is not more than 0 the program stops.
- The arms of a `match` are tried from the top. On an enum or struct they have to cover every value, or end with
  `_`. On numbers, chars, bools or text nothing runs when no arm fits. The value is worked out once.
- Matching an enum or struct takes it apart: each name owns its part, and what got no name is freed. Matching
  through `&` only looks, and owned parts are lent to the arm. Text that is kept in a variable is only looked at too.
- `Some(mut n)` names the place in the value, like `for mut x in items`: `if let Some(mut n) = self.count { n += 1; }`.
  The value has to be one that can change, a `mut` variable, a part of one or a `&mut`, and it stays where it is. In a
  `for` too: `for (name, mut age) in people { age += 1; }`. The names of a `let` never change.
- A pattern looks into a `Box` by itself: `Expr.Neg(Num(n))`. Owned values can't be moved out of a box this way, match
  on a reference and `clone()` them.
- A `match` only looks at a list, so owned items are lent and the list stays. As a value and inside an enum every length
  has to be covered: `[]` and `[x, ..]` do that together.
- Every side of a `|` gives the same names with the same types. A condition after `if` can't move anything or use `?`,
  and an arm with one doesn't count as covering its pattern.
- A lowercase name in a pattern is always a new name. To compare with a variable write `n if n == limit`.
- A name that starts with a capital letter is a variant or a constant, a global without `mut`: `LIMIT =>`. One of
  another module says so, `keys.UP =>`, and a range takes them too, `0..=LIMIT =>`.
- A `defer` can't return, break or use `?`, and can't move a value from outside of it.

`undo { ... }` takes back what its block changed when the block fails, so nothing is left half done:

```
func send(mut self, from: int, to: int, amount: int) -> Result[int, String] {
    undo {
        self.accounts[to].balance += amount;
        self.take(from, amount)?;
    }
    return Ok(amount);
}
```

- The block fails when a `?` or a returned `Err` or `None` leaves it. Reaching the end, `break`, `continue` and any
  other return keep the changes. A block that can't fail is an error.
- Everything that outlives the function goes back: `self`, `&mut` parameters, variables a func value uses from
  around it, and globals, also the ones changed by functions the block calls. The result is worked out first, then
  the defers of the block run, then things go back, then the defers outside run.
- What may change is copied first. A push and a single item like `v[i].x = 1` outside a loop only cost that item.
  Anything else, like a `mut self` method or a map insert, copies the whole value it may change.
- Printed text, written files and memory changed through raw pointers stay as they are. What needs `ikwid`, calling a
  `&func` parameter and changing something that holds a raw pointer are errors in the block. A panic ends the program.

## Ownership

These are the rules from [why.md](why.md) in short:

- `String`, `Vec`, `Map`, `Box`, and the structs, enums and arrays that hold one own memory. Everything else is
  copied.
- An owned value moves when it is assigned, passed or returned. A moved variable can be used again once it gets a
  new value.
- A value can't be moved inside a loop body unless it gets a new value there too.
- In an `if` or a `match`, a value counts as moved if any branch that keeps going moved it.
- Moving `p.field` out of a variable moves only that field. The other fields stay usable, but `p` as a whole
  can't be used until the field gets a new value with `p.field = ...`.
- Values can't be moved out of an index, a box or a global. Use `remove` or `pop` instead.
- `&x` and `&mut x` go to a function or into a variable, see [References in variables](#references-in-variables).
  They can't be kept in a struct, an enum of yours, a `Vec` or a `Map`.
- `&` and `&mut` also lend a value made right there, like `total(&Vec.from([1, 2]))`. It lives until the
  statement ends, so what `&mut` changes in it is gone after that.
- A slice `a[i..j]` follows the same rules, it can't outlive the array or `Vec` it looks at.
- In one call, a variable can be lent as `&mut` once, or as `&` any number of times, but not both.
  Different fields of one variable are apart: `self.cars.step(&self.town)` is fine. Two items of a `Vec`, two fields
  behind one `Box` and the fields of a global are not.
- While a part of an expression is still looked at, the parts after it can't free it: `print(v[0], clear(&mut v))` is
  an error, and so is `v[0].push(grow(&mut v))`. Work the second part out first and keep it in a variable.
- A function that a global that owns memory, or a part of one, is lent to can't change that global on its own, and
  neither can the functions it calls. The same goes for the body of a loop over a global.
- When it was lent with `&mut`, the function can't loop over that part by the global's name, `match` on it or lend it
  to a call that changes something either. Reading it is fine.
- A `match` through a `&` lends what its names are bound to, so the arm can't change or move that part.
- A `String` given to a `str` parameter is lent, unless the function keeps the `str`, for example by storing it
  or returning it. The compiler works that out for every function.
- A fresh owned value, like the result of a call, can be used where it is only read: compared, given to `len`,
  used as a key, or the receiver of a method that only reads it, like `make().contains(x)` or an `&self` method.
  It is dropped right after. Its fields and items can be read too, like `line.split(" ")[1]` or `make().name`,
  and then it lives until the end of the statement, or of the `if` or `while` condition. A field or item of
  it can't be moved out, `.clone()` it to keep it. A slice of it, or `as_ptr`, needs a variable first.

`for mut x in items` changes the items of an array, a `Vec` or, as `for key, mut x in map`, the values of a `Map`.
Wherever the body says `x` it means `items[i]`, so `items` can be used in the body too. Taking the item it is at out of
`items` there is a panic, like any wrong index.

`for x in items` over items that own memory lends each item to `x`, like a `&` parameter: `x` can be read and
lent on, but not kept or moved. Until the loop ends, the variable holding the items can't change or move.

### References in variables

```
p = &mut players[i];
p.hp -= 5;
p.name.push("!");
players.push(next);   // p is not used below, so this is fine
```

A reference or a slice in a variable is good as long as what it looks into stays as it is:

- After `players` changes or moves, a reference into it can't be used anymore. After a `&mut` one was made, even reading
  `players` ends it. Below its last use a reference is in nobody's way, there is nothing to give back.

  ```
  error: 'p' looks into 'players', which was used on line 3
   4 |     p.hp = 1;
     |     ^
     = help: use 'p' before that, or make a new reference after it
  ```
- `players[i]` is worked out once, where the reference is made. Changing `i` later doesn't move it.
- Another field of the same variable is free: with a reference into `game.players`, `game.score += 1` is fine. An index
  isn't told apart, `v[0]` and `v[1]` count as the same. A method takes all of its `self`, and so does a union.
- `q = &p.name` looks through `p`, so it ends with it. `q = p` is another reference to the same place.
- A `mut` variable with a `&` reference, a slice or an `Option[&T]` can look at something else later:

  ```
  mut best = &players[0];
  for p in players {
      if p.hp > best.hp {
          best = p;
      }
  }
  print(best.name);
  ```

  From then on it counts as looking into everything it ever looked into. What it gets has to be declared before it, and
  the loop around it can't change that thing. A `&mut` one looks at the same place all its life.
- Any function may change a global, so a reference into a mutable global that owns memory lends it until its block ends.

### Returning references

A function can give back a `&T`, a `&mut T`, a slice, or an `Option` of one:

```
func strongest(team: &mut Vec[Player]) -> &mut Player { ... }

func find(team: &Vec[Player], name: str) -> Option[&Player] {
    for p in team {
        if p.name == name {
            return Some(p);
        }
    }
    return None;
}

heal(strongest(&mut team));
strongest(&mut team).hp += 1;
if let Some(p) = find(&team, "ada") {
    print(p.hp);
}
```

There is nothing you have to annotate, the rule is always the same:

- What a method gives back looks into `self`. What another function gives back looks into all of its reference
  arguments that could hold such a value. Those are lent for as long as the result is used.
- `-> &T from a` says that it looks into `a` only, so the others are free right after the call. The function is checked
  against it:

  ```
  func pick(books: &Vec[String], order: &Vec[int]) -> &String from books {
      return &books[order[0]];
  }
  ```
- The function has to give back something that a reference parameter looks at, in a method something in `self`. A local, a
  parameter passed by value, a `...T` or a global doesn't compile.
- A `defer` that changes what is given back doesn't compile either, it would run before the caller sees it.
- The arguments need a name: `first(&make())` looks into a value that is gone after the line.
- A func value, an `async func` and an `extern func` can't give back a reference.
- An `Option[&T]` follows the rules of a reference: it goes to a function or into a variable, not into a struct or a `Vec`.

## Builtins

| | |
|---|---|
| `print(a, b, ...)` | prints its values separated by spaces, then a newline, structs and lists too |
| `print_inline(a, b, ...)` | the same without the newline, and it shows right away, for a question or progress |
| `eprint(a, b, ...)`, `eprint_inline(a, b, ...)` | like `print` and `print_inline`, on stderr |
| `dbg(x)` | shows the place, the code and the value of `x` on stderr and gives `x` back, so it goes around any part of an expression. `dbg(x);` alone only looks at `x` |
| `panic(message)` | stops the program, see below |
| `todo()`, `unreachable()` | stop it too, for code that is not written yet and for a place no run should get to. Both take a message, and a function may end with them instead of a `return` |
| `assert(cond)` | panics when `cond` is false, `assert(cond, message)` says why, see below |
| `len(x)` | of an array, slice, `Vec`, `Map`, `str` or `String` |
| `box(x)` | puts `x` in a `Box` |
| `abs(x)`, `min(a, b)`, `max(a, b)` | on any number type |
| `to_string(x)` | any basic value as a `String` |
| `parse_int(s)`, `parse_float(s)` | `Option[int]`, `Option[float]`. `parse_int(s, 16)` reads another base, from 2 to 36 |
| `read_line()` | the next line of stdin without its newline, `None` at the end |
| `read_file(path)` | `Result[String, String]` |
| `write_file(path, text)` | `Result[int, String]`, the bytes written |
| `include_str(path)` | the text of a file as a `str`, read while the program is built. `path` is in quotes and starts from the source file |
| `include_bytes(path)` | the same for any file, like a picture or a sound, as a `[]u8` |
| `args()` | the arguments of the program as a `Vec[String]`, without its name |
| `arg_count()`, `arg(i)` | the command line, `arg(0)` is the program |
| `is_null(p)` | whether a raw pointer is null |
| `ptr_from(address)` | a raw pointer to an address, see [Raw pointers](#raw-pointers) |
| `ptr_to(x)` | the address of a variable or a part of one, see [Raw pointers](#raw-pointers) |
| `from_c(p)` | a nul ended C string as a `String`, needs `ikwid` |
| `str_from(p, n)` | the `n` bytes at a `*u8` as a `str`, needs `ikwid`, see [Raw pointers](#raw-pointers) |
| `slice_from(p, n)` | the `n` items at a `*T` as a `[]T`, needs `ikwid`, see [Raw pointers](#raw-pointers) |
| `wrapping_add(a, b)`, `wrapping_sub(a, b)`, `wrapping_mul(a, b)` | on integers, going around instead of stopping on overflow |
| `size_of(T)`, `align_of(T)` | the size and alignment of a type in bytes, as a `uint` |
| `owns_memory(T)` | whether a `T` owns memory, like `String` or a struct holding a `Vec`. `if owns_memory(T)` in a generic function is decided per type, so only the side that is taken has to make sense for it |
| `asm("code", "constraints", ...)` | inline assembly, see [Inline assembly](#inline-assembly) |

A program that has a function or variable called `args`, `eprint`, `dbg`, `todo`, `unreachable`, `include_str` or
`include_bytes` gets its own.

Every number type has `MAX` and `MIN`, like `int.MAX` or `u8.MIN`, and `float` and `f32` have `EPSILON`, `INFINITY` and
`NAN` too.

Methods of the builtin types:

- **Numbers.**
  - `clamp(low, high)`, and `sign()`, which is -1, 0 or 1
  - integers: `pow(n)`, and `checked_add(b)`, `checked_sub(b)`, `checked_mul(b)`, `None` when it overflows, and
    `saturating_add(b)`, `saturating_sub(b)`, `saturating_mul(b)`, which stop at `MAX` or `MIN`
- **`char`.**
  - `is_digit()`, `is_letter()`, `is_alnum()`, `is_space()`, `is_upper()`, `is_lower()`. Letters are those of every script,
    digits only `0` to `9`
  - `to_upper()`, `to_lower()`, `to_digit(base = 10) -> Option[int]`
- **`String`.**
  - `String.new()`, `String.from(s)`
  - `push(s)`, `push_char(c)`
  - `contains(s)`, `find(s) -> Option[int]`, `slice(start, end)`, `clone()`
  - `starts_with(s)`, `ends_with(s)`, `trim()`, which drops spaces, tabs and line ends at both ends, `trim_start()` and
    `trim_end()` for one of them
  - `strip_prefix(s)` and `strip_suffix(s)`, an `Option` with what is left, `None` when it is not there
  - `split_once(sep) -> Option[(String, String)]`, what is before and after the first `sep`, `find_last(s) -> Option[int]`
  - `lines() -> Vec[String]`, `repeat(n)`, `pad_left(width)`, `pad_right(width)`
  - `split(sep) -> Vec[String]`, the pieces between each `sep`, empty ones too, and `words() -> Vec[String]`,
    the runs of text between spaces, tabs and line ends. `for word in text.words()` copies nothing as long as its
    body leaves `text` alone, the same for `split` and `chars`
  - `replace(old, new)`, every `old` as a new text, `to_upper()` and `to_lower()`, for Latin, Greek, Cyrillic and
    Armenian letters. Each letter becomes one letter, so `ß` stays, and `i` becomes `I` in every language
  - `chars() -> Vec[char]`, `bytes() -> Vec[u8]`
  - `as_ptr() -> *u8`, the bytes in place, needs `ikwid`
  - `pop() -> Option[char]`, `insert(at, s)`, `remove(at) -> char`, `truncate(n)`, `clear()`,
    `shrink()`. A place is counted in
    bytes, as in `slice`, and one in the middle of a char panics

  A `str` has the methods that only read.
- **`Vec[T]`.**
  - `Vec.new()`, `Vec.from([...])`, and just `[...]` where a `Vec` is expected, like `v: Vec[int] = [1, 2, 3];`
  - `push(x)`, `pop() -> Option[T]`, `insert(i, x)`, `remove(i) -> T`, `clear()`, `swap(i, j)`
  - `contains(x)`, a slice and an array have it too. `contains(&x)` when the items are structs
  - `reserve(extra)`, room for `extra` more items, the length does not change
  - `shrink()`, gives back the memory after the last item, for one that is done growing. A `Map` and a `String` have it too
  - `as_ptr() -> *T`, needs `ikwid`
- **`Map[K, V]`.**
  - Keys are integers, `char`, `bool`, `str`, `String`, and tuples, structs, enums, arrays, `Vec`s and boxes of them:
    `Map[(int, int), Tile]`. No floats, and no type with an `impl Eq`. Looking for a key only lends it, `insert` keeps it.
  - `Map.new()`
  - `insert(k, v)`, `remove(k) -> Option[V]`, `clear()`, `shrink()`
  - `Map.from([(k, v), ...])`
  - `contains(k)`, `keys() -> Vec[K]`, `values() -> Vec[V]`
  - `get(k) -> Option[V]`, a copy of the value, and `get_or(k, x)`, which is `x` when the key is missing
  - `m[k]` panics when the key is missing. Keys of a `String` map can be looked up with a `str`, or with a lent `&String`, and `contains` on a
  `Vec[String]` takes them the same way.
- **`Option` and `Result`.**
  - `is_some()`, `is_none()`, `is_ok()`, `is_err()`
  - `unwrap()`, `unwrap_or(x)`, `ok_or(e) -> Result[T, E]` on an `Option`
  - `expect(text)`, what is inside, or a panic with `text` and the error of an `Err`
  - `map(f)`, with `f` of what is in a `Some` or an `Ok`, and `map_err(f)` for an `Err`
  - `and_then(f)`, for an `f` that can fail as well, `or(other)`, and `unwrap_or_else(f)`, which only runs `f` when it is needed
  - `take()` on an `Option` gives what is in it and leaves `None`, `ok()` and `err()` turn a `Result` into an `Option`

Everything in [`std.vec`](#the-standard-library) is a method of `Vec` too, and `join(sep)` of a `Vec[String]`. No
import is needed, and they go one after another:

```nili
names = people.filter(func(p: &Person) -> bool { return p.age > 17; })
              .map(func(p: &Person) -> String { return p.name.to_upper(); });
print(names.join(", "), names.last());
```

`v.last()` is the item `v[len(v) - 1]`, so an empty `Vec` panics. `v[a..b]` is a slice of a `Vec`, for a call that takes
a `[]T` or for a `for`, and `Vec.from(v[a..b])` a copy of those items. The `Vec` can't change while something looks
at a slice of it.

`Vec.new()`, `Map.new()`, `None`, `Ok(x)` and `Err(e)` take their type from where they go. Write the type out
when there is nothing to take it from: `v: Vec[int] = Vec.new();`.

## The standard library

`import std.name;` takes a module that comes inside the compiler, so `std` is not a directory name the program's
own imports can use.

- `std.vec`, for any `Vec[T]`. The helpers take a `&func`, so a closure can go in:
  - `sort(&mut v)` for a `T: Ord`, and `sort_by(&mut v, less)`, both stable
  - `contains(&v, &x)` and `index_of(&v, &x) -> Option[int]` for a `T: Eq`
  - `max_at(&v)` and `min_at(&v) -> Option[int]` for a `T: Ord`, and `v.max()` and `v.min() -> Option[T]`, copies
  - `sort_by_key(&mut v, key)`, stable, `key` runs once for each item, and `binary_search(&v, &x) -> Result[int, int]` in
    a sorted one: `Ok` with where it is or `Err` with where it would go
  - `reverse(&mut v)`
  - `map(&v, f) -> Vec[U]`
  - `retain(&mut v, keep)`, and `filter(&v, keep) -> Vec[T]`, a new one with copies
  - `extend(&mut v, more)`, which moves the items of the `Vec` `more` to the end
  - `find(&v, test) -> Option[int]`
  - `any`, `all` and `count` with a test
  - `fold(&v, start, step)`, and `v.sum()` of numbers
  - `get(&v, i) -> Option[T]`, a copy, `None` out of range, and `v.first()` like `v.last()`
  - `take(&v, n)` and `skip(&v, n)`, `chunks(&v, n)` cut into pieces and `windows(&v, n)` every `n` neighbours, and
    `zip(&v, &w) -> Vec[(T, U)]`, all with copies
  - `flat_map(&v, f)`, `filter_map(&v, f)` for an `f` that gives an `Option`, `group_by(&v, key) -> Map[K, Vec[T]]`
  - `truncate(&mut v, n)`, `resize(&mut v, n, x)`, `fill(&mut v, x)`, and `dedup(&mut v)`, which drops an item equal to the one
    before it

  Each one takes a function that gets `&T`.
- `std.set`: a `set.Set[T]` holds each value once, `T` is anything a `Map` key can be. `set.new()` and
  `set.from(v)`, then `insert(x) -> bool`, true for a new one, `contains(&x)`, `remove(&x)`, `len()`, `clear()`,
  `values() -> Vec[T]`, and with another set `union(&s)`, `common(&s)` and `without(&s)`. `==` works.
- `std.deque`: a `deque.Deque[T]` takes and gives items at both ends. `deque.new()` and `deque.from(v)`, then
  `push_back(x)`, `push_front(x)`, `pop_back()`, `pop_front()`, copies with `first()`, `last()` and `get(i)`, `len()`,
  `is_empty()`, `clear()` and `values()`.
- `std.heap`: a `heap.Heap[T: Ord]` gives the smallest item first. `heap.new()`, `heap.from(v)` and
  `heap.largest_first()`, then `push(x)`, `pop() -> Option[T]`, `first()`, `len()`, `is_empty()`, `clear()`, and
  `for x in h { }` takes everything out in order. For jobs with a priority write an `impl Ord` that compares it.
- `std.sorted_map`: a `sorted_map.SortedMap[K: Ord, V]` keeps its keys in order. `sorted_map.new()`, then `insert(k, v)` and
  `remove(&k)`, which give the old value, `get(&k)` and `contains(&k)`, `change(&k, func(v: &mut V) { })` in place,
  `first()`, `last()`, `pop_first()` and `pop_last()`, an `Option[(K, V)]`, `range(&from, &to)` without `to` itself,
  `items()`, `keys()`, `values()`, `len()`, `is_empty()` and `clear()`.
- `std.pool`: a `pool.Pool[T]` owns its items and gives a `pool.Key` for each. A key is a small value that can be kept in
  a struct, a `Vec` or a `Map`, and once its item is removed it finds nothing, also when a new item took the place.
  `pool.new()`, then `add(x) -> Key`, `get(key) -> Option[&T]`, `get_mut(key) -> Option[&mut T]`,
  `remove(key) -> Option[T]`, `contains(key)`, `values()`, a slice to loop over, `keys()`, `len()`, `is_empty()` and
  `clear()`. For things that point at each other, where a reference in a struct would be needed.
- `std.text`: `join(&parts, sep)`, `repeat(text, n)`, `pad_left(text, width)` and `pad_right(text, width)`,
  `lines(text)`, `from_bytes(&bytes) -> Result[String, String]`, `to_hex(&bytes)` and
  `from_hex(text) -> Result[Vec[u8], String]`.
- `std.math`, on `float`:
  - `PI`, `TAU`, `E`
  - `sqrt`, `cbrt`, `pow`, `exp`, `ln`, `log2`, `log10`
  - `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`, `cosh`, `tanh`
  - `floor`, `ceil`, `round`, `trunc`, `fmod`, `hypot`
  - `is_nan`, `radians`, `degrees`
  - on `int`: `gcd(a, b)` and `ipow(base, exp)`
- `std.os`:
  - `eprint(text)`, a line on stderr
  - `flush()`, what was printed goes out now, also into a file or another program
  - `exit(code)`, which ends the program at once and drops nothing
  - `env(name) -> Option[String]` and `env_or(name, fallback)`
  - `set_env(name, value)` and `unset_env(name)`, for this program and those it starts. Do it before other threads start
  - `current_dir() -> Result[String, String]` and `change_dir(path)`
  - `remove_file(path) -> Result[bool, String]` and `temp_dir()`
  - `path_join(base, part)`, `path_dir(path)`, `path_base(path)` and `path_ext(path)`
  - `shell(command) -> int`, the exit code of the command, run by the shell
  - `run(program, &args, input) -> Result[Output, String]` runs a program without a shell reading its arguments,
    with `input` on its stdin. `Output` has `code`, `out` and `err`. A program that is not there gives a
    `code` that is not 0, and `err` says why
  - `start(program, &args) -> Result[Process, String]` starts one and goes on at once. `p.write(text)?` goes to its stdin and
    `p.close_input()` ends that, `p.read_line()?`, `p.read(max)?` and `for line in p { }` give what it writes to stdout,
    stderr stays shared. `p.is_running()`, `p.kill()`, and `p.wait() -> int` closes its stdin, throws away what it still
    writes and gives the exit code. It runs on when the `Process` goes away
  - `is_windows()`
  - `now_ms() -> int`, milliseconds since 1970. To measure how long something took use `time.ticks()`
- `std.fs`, files and directories beyond `read_file` and `write_file`. What can fail gives a `Result` with the reason:
  - `exists(path)`, `is_dir(path)`, `list(path) -> Result[Vec[String], String]`, the sorted names in it
  - `make_dir(path)` with the ones above it, `remove_dir(path)` when it is empty, `rename(from, to)`
  - `remove_all(path)` removes a file, or a directory with everything in it. Of a link only the link goes
  - `copy(from, to)`, `size(path)` in bytes, and `modified(path)` in milliseconds since 1970
  - `read_bytes(path) -> Result[Vec[u8], String]` and `write_bytes(path, &bytes)`, for files that are no text
  - `append(path, text)` writes at the end of a file, a new one when it is not there
  - `open(path) -> Result[File, String]` for a file too big to read at once: `for line in fs.open(path)? { }`, or
    `f.read_line()? -> Option[String]` and `f.read(max)?`, which gives empty text at the end
  - Windows does not rename or remove a file that is still open, `f.close()?` it first.
  - `create(path) -> Result[File, String]`, then `f.write(text)?`. `f.close()?` says whether all of it reached the
    file. A `File` closes itself when it goes away
  - `edit(path)` opens one that is there to read and to write. `f.seek(at)?` goes to a byte, `f.position()?` and `f.size()?` say
    where it is and how long the file is, with `open` and `create` too
- `std.net`, connections over tcp and packets over udp. What can fail gives a `Result` with the reason:
  - `listen(host, port) -> Result[Listener, String]`, with `"127.0.0.1"` for this computer alone and `"0.0.0.0"` for
    everybody. Port 0 takes one that is free, `l.port` says which. `l.accept()?` waits for the next `Conn`
  - `connect(host, port) -> Result[Conn, String]`
  - `c.read(max)?` gives what has come and waits for the first of it, empty text is the end. `c.read_line()?` is an
    `Option[String]`, and an error for a line over 65536 bytes or the `max` it is given
  - `c.write(text)?` sends all of it, `c.timeout(ms)` makes a read or write that waits longer an error, `c.peer()` is
    who is at the other end. Both close themselves when they go away
  - For many at once give each one a thread: `thread.start(l.accept()?, serve)`
  - `c.writer()` gives a `Writer` for another thread, with `write(text)` and with `end()`, after which a `read` that waits is at
    the end
  - `udp(host, port) -> Result[Udp, String]` takes packets, port 0 for one that is free. `u.send(text, host, port)?`,
    `u.receive()? -> Packet` with `text`, `host` and `port`, and `u.timeout(ms)`. Packets can get lost
- `std.big`, whole numbers of any size. `big.from(5)`, `big.from_i128(n)`, `big.parse(text)` and `big.parse(text, 16)` make an `Int`,
  and `+ - * / %`, `==` and `<` work between two of them, with the signs `int` has. `text(base)`, `to_int()` and
  `to_i128()`, which are `None` when it doesn't fit, `to_float()`, `to_bytes()` and `big.from_bytes(&bytes)` with the highest
  byte first. `pow(n)`, `sqrt()`, `gcd(&b)`, `div_rem(&b)`, `mod(&b)` that is never below zero, `pow_mod(&n, &m)`,
  `inverse_mod(&m)`, `shift_left(n)`, `shift_right(n)`, `bits()`, `abs()`, `negated()`. Not for keys and other secrets: how long
  it takes tells about the numbers
- `std.decimal`, numbers with a point that are exact, for money: `decimal.parse("19.99")` or `decimal.new(1999, 2)`.
  - `+ - * %` are exact, `/` is until 34 digits. `2.50` stays `2.50` and is `==` to `2.5`, `trimmed()` takes the zeros away
  - `d.round(2)` and `d.divide(&by, 2)` round to the nearest and a 5 to the even digit. The last argument is another way:
    `decimal.Rounding.HalfUp`, `Cut`, `Away`, `Floor`, `Ceil`
  - `d.split(3)` gives parts that together are exactly `d`: 10.00 is 3.34, 3.33 and 3.33
  - `to_int()`, `to_float()`, `pow(n)`, `abs()`, `negated()`, `places_of()`
- `std.cli`, command line options. `mut a = cli.new("what the program does");`, then ask for each one with its help:
  - `a.flag("verbose", "v", "say more")` is a `bool`, `a.text("out", "o", "where to", "-")` and
    `a.number("jobs", "j", "how many", 4)` have a fallback, `a.value(name, short, help)` is an `Option[String]` and
    `a.values(...)` every one that was given. The short name can be `""`
  - after the options, `a.argument("file", "what to read")` has to be there and `a.rest("file", "more")` takes the others
  - `a.done()` at the end prints the help for `--help`, and ends the program with 2 when an option is unknown, a value
    is missing or something is left over
  - `--out x`, `--out=x`, `-o x`, `-o=x` and `-xv` for two flags all work, and nothing after `--` is an option. A value
    that starts with `-` needs the `=`
- `std.regex`: `r = regex.new("(\\w+)@(\\w+)")?`, the error says where the pattern is wrong
  - `r.matches(text)` whether it is anywhere, `r.find(text) -> Option[Match]`, `r.find_all(text) -> Vec[Match]`. A
    `Match` has `start` and `end` in bytes, `text`, and `groups`, an `Option[String]` for each `( )`
  - `r.replace(text, "$2 at $1")`, where `$0` is the whole match and `$$` a `$`, and `r.split(text)`
  - It knows `. [a-z] [^a-z] \d \w \s \D \W \S \b \B ^ $ | ( ) (?: ) * + ? {2} {2,} {2,5}`, a `?` after one of those
    for as few as possible, and at the start `(?i)` for any case, `(?m)` for `^` and `$` at every line and `(?s)` for a
    `.` that takes line ends too. There is no looking ahead or back and no `\1`
  - A search takes time in step with the text, so a pattern like `(a*)*b` can't make it hang
- `std.time`:
  - `sleep(ms)` waits, `now() -> Time` is now as the clocks here show it, `now_ms()` milliseconds since 1970,
    `ticks()` nanoseconds that only go forward, the difference of two is how long something took
  - a `Time` has `year`, `month`, `day`, `hour`, `minute`, `second`, `ms` and `offset`, the minutes it is ahead of utc.
    `utc(ms)` and `local(ms)` make one, `date(y, m, d)` one at midnight in utc, and `parse("2026-12-23T14:05:09+03:00")`
    gives an `Option`
  - `t.format("%d %B %Y, %H:%M")`, `t.plus(3 * time.DAY)`, `t.weekday()`, 1 for monday, `t.day_of_year()` and
    `t.since_1970()`. `==` and `<` compare the moment, whatever the offset
  - `days_in(year, month)` and `is_leap(year)`
- `std.json`:
  - `decode(text) -> Result[T, String]` makes a value of the type it goes to, `team: Team = json.decode(text)?;`, and
    `encode(&x) -> String` writes one. `T` is a number, `bool`, `String`, `Vec`, `Option`, `Box`, `Map` with `String`
    keys, `Json`, or a struct of them. An enum whose variants hold nothing is the name of the variant. A key no field has
    is ignored, a missing one gives an `Option` field `None` and a field with a default value that one. For a key that is
    a word of the language write `_` after it, the field `in_` is the key `"in"`. Private fields stay out. The error says
    where it is, `team.0.age: expected a whole number, found a text`
  - `from_json(&v)`, `decode` for a `Json`
  - `parse(text) -> Result[Json, String]`, the error with a line and column
  - `write(&v) -> String`, compact with the keys of each object sorted, and `quote(text)`, a json string
  - `Json` is `Null`, `Bool(bool)`, `Whole(int)`, `Number(float)`, `Text(String)`, `List(Vec[Json])` or
    `Object(Map[String, Json])`. A number without a point or an `e` that fits an `int` is `Whole`,
    with all its digits. `number_at` and `int_at` take either
  - reading by a path of keys and positions between dots, like `"choices.0.message"`: `text_at`, `number_at`,
    `int_at` and `bool_at` give an `Option`, `count_at` how many items or fields, `keys_at` the sorted keys,
    `has` whether the path leads anywhere, and `write_at` the value there as json
- `std.http`, a server and requests to one:
  - `listen(host, port, max_body = 10000000) -> Result[Server, String]`, then `for req in server { }`. Each connection
    is read on a thread of its own, so a slow client holds up nobody, and `thread.start(req, handle)` answers many at
    once
  - `server.stop_on_signal()` before the loop ends it on ctrl c, `kill` or a service manager's stop. What came by then is
    still answered, and the loop waits up to 10 seconds for requests other threads are answering
  - A `Request` has `method`, `path`, `query`, `headers`, `body` and `peer`, `req.header(name)` and `req.param(name)`
    give an `Option`, the second one from the query with `%20` and `+` turned back. `http.decode(s)` does that for a path
  - Answer it once: `req.text(body)`, `req.html(body)`, `req.json(body)` or `req.reply(status, &headers, body)`. One
    that goes away without an answer gets a 500
  - A request that is not clean http gets a 400 and one with a body over `max_body` a 413 before the program sees it. There
    is a limit of 512 connections at once
  - `req.take_over(&headers) -> Result[net.Conn, String]` answers with a 101 and gives you the connection, for protocols that
    begin as http
  - `listen_tls(host, port, certificate, key, max_body = 10000000)` is the same with https, `std.tls` below tells about the
    two files
  - `get(url, &headers)`, `post(url, &headers, body)` and `request(method, url, &headers, body)`, each
    `-> Result[Response, String]`. A `Response` has `status` and `body`. A header is `"Name: value"`
  - `https` is done by `std.tls`. Only with a proxy set, a user and password in the url or a Linux without OpenSSL it all
    goes through the `curl` program, on its stdin, so a key never shows on a command line. `Err` means there was no
    answer at all, a 404 is a `Response`
- `std.websocket`, a connection that stays open and takes messages both ways:
  - On a server `websocket.accept(req) -> Result[Socket, String]` for a request of `std.http`. A page of another site gets a
    403, `accept(req, any_origin = true)` lets it in
  - `websocket.connect("wss://host/path", &headers)` is the other end, headers can be left out
  - `s.receive() -> Result[Option[Message], String]`, a `Message` is `Text(String)` or `Bytes(Vec[u8])`, and `None` is the end:
    `while let Some(m) = s.receive()? { }`. Pings are answered on the way
  - `s.send(text)?`, `s.send_bytes(&bytes)?`, `s.ping()?` and `s.close(code = 1000, reason = "")`. `s.closed_with()` is the code and the
    reason of the other end
  - `s.sender()` is a handle that sends from another thread while this one receives, with `share()` for one more. To tell
    everybody something keep one of each socket in a `thread.mutex`
  - `s.timeout(ms)` is how long `receive` waits for a sign of the other end. A message over `most` bytes, 10 MB when nothing is
    said, ends the connection
- `std.tls`, connections of `std.net` that nobody on the way can read, by the library the system keeps up to date:
  OpenSSL on Linux, LibreSSL on macOS and Schannel on Windows. A program finds it when it runs, nothing is linked in:
  - `connect(host, port) -> Result[net.Conn, String]`. It is TLS 1.2 or 1.3, and the certificate has to be for that host
    and from somebody the system trusts. The environment variable `SSL_CERT_FILE` names a pem file with others to trust
    instead, for a server of your own
  - `start(conn, host)` goes on in tls on a connection that is there already, for protocols like smtp
  - `listen(host, port, certificate, key) -> Result[Listener, String]`, and `accept()` on it like in `std.net`. Or
    `id = tls.identity(certificate, key)?` once and `id.accept(conn)` for each connection
  - `certificate` and `key` are the paths of two pem files, what certbot calls `fullchain.pem` and `privkey.pem`. New ones
    count from the next `identity` or `listen` on. Windows only sends the certificates in between that its own store
    knows
  - `works()` tells whether the system has a library for it
- `std.hash`: `sha256(text) -> String` in hex, `sha256_bytes(&bytes) -> Vec[u8]`. Not for passwords.
  `hmac_sha256(key, text)` and `hmac_sha256_bytes(&key, &bytes)` sign something with a key. `sha1_bytes(&bytes)` is broken
  and only there for old formats that ask for it
- `std.bench`: what `nili bench` measures with. `hide(value)` gives the value back and the compiler no longer knows what it
  is, `time(func() { ... })` runs something for about a second and gives a `Timing` with `ns`, `least`, `spread` and `runs`,
  `say(ns)` makes `1.23 us` of it
- `std.base64`: `encode(&bytes) -> String`, `decode(text) -> Result[Vec[u8], String]`
- `std.url`, the parts of a url:
  - `parse(link) -> Result[Url, String]` with `scheme`, `path` and, each an `Option`, `user`, `host`, `port`, `query` and
    `fragment`. `print(u)` writes it again, `u.join("../b")?` is where a link on that page leads
  - `u.param("q") -> Option[String]`, `u.params()` gives all of them in their order, turned back into what they mean
  - `url.encode(text)` for one part of a url, `url.decode(part) -> Option[String]`, and `url.query(&pairs)` makes `a=1&b=2`
- `std.toml`: `parse(text) -> Result[json.Json, String]` and `write(&v) -> Result[String, String]`. It is the `Json` of `std.json`,
  so `json.text_at(&v, "server.host")` reads it and `json.from_json(&v)` makes a struct of it. All of toml 1.1, dates are a
  `Text` like `2026-12-30T18:00:00Z`
- `std.log`, lines on stderr with the time and how bad it is:
  - `log.debug(text)`, `info`, `warn` and `error`. `log.level(log.Level.Warn)` leaves out what is below, else the environment
    variable `NILI_LOG` says it, `debug info warn error off`, and without that it is `info`
  - `log.with("request", id).with("user", name).info("paid")` puts `request=7 user=ada` behind it. What `with` gives can be
    kept and used many times
  - `log.to_file(path)?` writes to the end of a file, `log.as_json()` makes each line a json object. All of it counts for
    every thread, and a line break in a text is written as `\n`, so nobody can make up lines
- `std.gzip`: `pack(&bytes) -> Vec[u8]` and `unpack(&bytes, most = 1000000000) -> Result[Vec[u8], String]`, an error when it would
  be more than `most` bytes
- `std.zip`: `zip.open(bytes)?` has `entries` with `name`, `size` and `modified`, `z.read(name)?` gives the bytes of one and
  `z.extract(dir)?` writes all, never outside of `dir`. `mut z = zip.new()`, `z.add(name, &bytes)?` and `z.bytes()` make one. Both
  that unpack take a `most` like `std.gzip`. Files with a password and ones over 4 GB are an error
- `std.csv`: `parse(text, separator = ',') -> Result[Vec[Vec[String]], String]` and `write(&rows, separator = ',')`. Fields
  in quotes can hold the separator, quotes and new lines
- `std.random`, a seeded generator that is not for secrets:
  - `random.new(seed)` or `random.from_time()`, then `r.next() -> u64`
  - `r.below(n)`, from 0 up to `n`; `r.between(low, high)`, `high` included
  - `r.fraction()`, from 0.0 up to 1.0
  - `r.coin()`
- `std.term`, the terminal:
  - `term.size() -> Option[Size]` with `columns` and `rows`, `term.is_shown()` and `term.is_typed()` whether the output and
    the input are a terminal
  - `keys = term.keys()?` takes it, then `keys.next() -> Key` waits for a key and `keys.within(ms) -> Option[Key]` only so
    long. A `Key` is `Char(char)`, `Ctrl(char)`, `Alt(char)`, `F(int)`, `Closed` when stdin ended, or one of `Enter Tab BackTab
    Backspace Escape Up Down Left Right Home End PageUp PageDown Insert Delete`. `term.keys(true)` also gives an empty screen
    without a cursor. Ctrl c is a key like the others then
  - After a key `keys.shift`, `keys.ctrl` and `keys.alt` say what was held, as far as the terminal tells: `Right` with
    `keys.ctrl` goes a word on. Shift with a letter is only the big letter. `keys.bytes` is what the terminal sent for the key
  - What else may come has to be asked for, all three work together: `term.keys(true, mouse: true, paste: true, resize: true)`
    - `mouse`: `Mouse(m)` with `m.button` (`Left Middle Right WheelUp WheelDown`), `m.action` (`Press Release Drag`), and
      `m.column` and `m.row` from 0
    - `paste`: `Paste` for text that came in one piece, it is in `keys.pasted`. Without it a pasted text is many keys
    - `resize`: `Resized(size)` when the window has another size
  - The terminal is as before when `keys` goes away or the program ends, also with a panic, but not when it is killed
  - `term.read_secret("password: ") -> Option[String]`, a line that is not shown
- `std.signal`, being asked to stop by ctrl c, `kill` or a service manager, on Windows also by closing the window:
  - `signal.catch()`, from then on the program doesn't end by itself, a second one ends it at once
  - `signal.asked() -> bool` for a loop, `signal.wait()` waits for it. Both catch too
- `std.secret`, random values from the system that nobody can guess:
  - `secret.token() -> String`, 32 random bytes in hex, `token(n)` for another count, and `secret.bytes(n) -> Vec[u8]`
  - `secret.below(n)`, from 0 up to `n`; `secret.uuid()`, a version 4 one
  - `secret.same(a, b)` compares two secrets in a time that doesn't tell how much of them was right
  - A recording of the program (`NILI_RECORD`) has these values in it
- `std.thread`, work spread over the cores. `map`, `each` and `both` return when everything they started is done:
  - `map(n, f) -> Vec[T]` works out `f(0)` up to `f(n - 1)` on several threads at once, the results in order
  - `each(n, f)` runs `f(i)` for every `i` from 0 up to `n`, `both(a, b)` runs two functions side by side
  - `cores()`, how many threads can run at once
  - The checker sees to it that nothing runs into another thread: a function given to `map` or `each` can't
    change a variable from around it, one side of `both` can't change what the other uses, and none of them may
    change a global, also not through a function it calls. `print` keeps each line whole. A function that is
    only passed along as a `&func` can't be checked there, so it needs `ikwid`
  - `spawn(data, f) -> Task[R]` runs `f(data)` on a thread of its own and goes on at once, `t.join()` waits for what it
    gives back and `t.is_done()` asks. `start(data, f)` is for an `f` that gives nothing back. `data` moves there and
    is all `f` gets: it can't use what is around it, nor a `mut` global. Several values go in a tuple. A program that
    ends doesn't wait for its threads
  - `let (out, inbox): (thread.Sender[Job], thread.Receiver[Job]) = thread.channel();` is a channel. `out.send(x)`
    never waits and is false when nobody will take `x`, `inbox.receive()` waits and is `None` once every `Sender` is
    gone or `out.close()` or `inbox.close()` was called, `inbox.try_receive()` doesn't wait, and `for job in inbox { }` runs to the end.
    `share()` on either makes another handle for another thread
  - `thread.mutex(value)` is a value several threads change one at a time: `m.change(func(v: &mut int) { *v += 1; })`,
    `m.get()` for a copy, and `m.share()` for another handle. `change` inside `change` of the same one panics
  - `thread.rwlock(value)` is one that is read more than changed. `r.look(func(v: &int) { })` runs on many threads at once,
    `r.change(f)` waits until nobody looks, and `get()` and `share()` are there too. `change` inside `look` panics
  - Which thread is first differs from run to run, so `nili replay` only repeats a program with `spawn` or `start` when
    that does not matter
- `std.c` holds the C functions these call. Like any `extern`, they need `ikwid`.

```
import std.vec;
vec.sort_by(&mut people, func(a: &Person, b: &Person) -> bool { return a.age < b.age; });
```

## async and await

```
func fetch(url: str) -> Result[String, String] { ... }

a = async fetch("http://example.com/a");
b = async fetch("http://example.com/b");
print(await a?, await b?);
```

- `async f(x)` starts `f(x)` on a thread of its own and goes on at once. It gives a `thread.Task[R]`, where `R` is what
  `f` returns, or `bool` when it returns nothing.
- `await t` waits until it is done and gives the result. `await t?` is `(await t)?`, so an `Err` goes on up from there.
  A task can be awaited once. `await tasks` for a `Vec` of them gives a `Vec` of all results, in their order.
- The arguments are worked out first and move to the thread. `f` can be a function of the program or of a module, also
  a generic one, not a method, a builtin or a func value. It can't take a reference, and neither it nor what it calls
  may touch a `mut` global. `thread.mutex` and `thread.channel` share something on purpose.
- A task nobody awaits runs on, but the program doesn't wait for it when `main` ends.
- Every function can use both, there is no other kind of function for it. Each task is a thread of the os, so thousands
  at once are fine and a million are not.
- `async` and `await` are only special in front of a name, both can still name a variable.

## Macros

```
macro swap(a, b) {
    old = a;
    a = b;
    b = old;
}

macro largest(a, b) { x = a; y = b; if x > y { x } else { y } }

macro id(Name) {
    struct Name { n: int }
    impl Name { func next(&self) -> int { return self.n + 1; } }
}

id!(UserId);

func main() {
    mut old = 1;
    mut b = 2;
    swap!(old, b);
    print(largest!(old, b), UserId { n: 4 }.next());
}
```

- `name!(...)` puts the body in its place before anything is checked, so an argument can be what a function can't take:
  a type, a name, something to assign to or a block `{ ... }`. Use a function wherever one can do it.
- With a `;` after it a call is statements, elsewhere it is the value the body ends with. Outside of functions the body
  is functions, types, impls and globals.
- A parameter stands for its argument everywhere in the body, also as a type, a field or the name of a function. An
  argument used twice runs twice, put it in a variable first when that matters. It keeps its own brackets:
  `square!(1 + 2)` with `n * n` is 9.
- The names a body declares are its own, they never meet one of the caller. `old` above is not the `old` in `main`.
  They end with the body too, only what stands outside of functions stays.
- `return`, `break` and `?` in a body are for the place that uses it.
- `pub macro` is for other files, `module.name!(...)` uses it there. Its body still sees the functions, types and
  imports of its own file, also the ones that are not `pub`, but can't change a global of it. A `pub func` can.
- A macro can use other macros, not itself. The number of its arguments is fixed.
- An error in what a macro makes is shown at the call with the macro's name. `nili test` doesn't find a `test_` function
  that a macro of another file makes.
- `macro` is only special in front of a name, it can still name a variable.

## Panics

These stop the program with exit code 101, and print a message with the place it happened:

- `panic(...)`, and an `assert` that is false
- integer overflow, division or remainder by zero, and shifting by the width of the type or more
- an index or slice out of bounds
- a missing map key
- `unwrap()` on `None` or `Err`
- an invalid `char` conversion
- heap allocation failure for an owned value, including a `String`, `Vec` or `Map` capacity that exceeds the runtime's signed byte count (`out of memory`)
- `main` returning a value outside `0..255`
- a function that calls itself so deep that the stack is full, in the main thread and in those of `std.thread`

```
panic at app.nili:12:9: integer overflow
```

It can also say how the program got there, each line with the place of a call:

```
panic at app.nili:3:16: index 7 out of bounds for length 2
  in Items.get
  from app.nili:8:19 in total
  from app.nili:14:5 in main
```

`nili test`, `nili debug`, `nili replay` and builds with `-g` or `-O0` do that, and `--trace` turns it on for `nili run` and
`nili build`. It isn't always on because a program that mostly calls very small functions gets slower, one that mostly
loops doesn't. Calls that repeat are one line with how many there were. The lines are about the thread that
panicked, up to where it started.

A panic on a thread of `thread.start`, `thread.spawn` or `async` ends only that thread, with the same message. What it held
of files, connections, locks, channels and everything else with a `drop` is let go, so nobody waits for it forever. Its other memory
is not given back, and a `defer` or `undo` on the way doesn't run. `await t` and `t.join()` go on with the panic,
`t.try_join()` is `None` then. A part of `thread.map`, `each` or `both` that panics is a panic of whoever asked for them. In a server
where each request has its own thread, one that panics gets a 500 and the others don't notice.

A panic that depends on what came in is hard to see again. Run the program with `NILI_RECORD=crash.rec` and it
keeps every input it gets: its arguments, the lines it reads from stdin, the files it reads, `os.env`, the clock
(and so `random.from_time`), and what `os.run` and `os.shell` gave back. When it panics, it writes them to
`crash.rec`. Then

```
nili replay crash.rec app.nili
```

builds the program and runs it on those inputs instead, with no stdin, files or programs needed, so it panics in
the same place again, also under a debugger or with prints added before the panic. A program that ends without
a panic writes nothing. If the replayed program asks for its inputs in another order, for example after a change
that reads one more line, or hits a malformed record, replay stops and names the input. Worker calls keep the
payload of the record they selected, but replay does not reproduce thread scheduling or guarantee request order.

`std.os.run(program, args, input)` starts an executable without a shell, preserving argument boundaries.
It returns stdout and stderr separately, or an error if the capture files cannot be prepared or read.
An embedded NUL in the program name or an argument is an error. On POSIX, an executable that could not
be found reports status 127; another start failure reports 126. Use `std.os.shell` to interpret shell syntax.
A recording of process calls should be replayed with the same compiler version that created it.

## Talking to C

```
extern func strlen(s: str) -> u64;

ikwid func c_length(s: str) -> int {
    return int(strlen(s));
}
```

An `extern func` can take and return numbers, `bool`, `char`, raw pointers and structs of them, and it can take a
`str`, which is passed as a nul ended copy. A text can also go where the function wants a `*u8`, so that one can be
null too. Calling an `extern` function needs `ikwid`, and so do `from_c` and `Vec.as_ptr()`.

Structs go to C and come back by value, the way each system's C compiler does it. The fields have to be the ones C has,
in the same order:

```
struct Color { r: u8, g: u8, b: u8, a: u8 }

extern func ClearBackground(color: Color);
```

A `...` at the end takes any number of arguments more. Small numbers become an `i32` and an `f32` a `float` on the way,
like in C:

```
extern func printf(format: str, ...) -> i32;

ikwid func main() {
    printf("%d %.2f %s\n", 42, 1.5, "seal");
}
```

A C name that is a word of Nili, or that you want to call something else, goes in front:
`extern("match") func c_match(x: i32) -> i32;`. `c_long` and `c_ulong` are C's `long`, which is an `i32` on Windows and
an `int` elsewhere.

Libraries are linked with `nili build app.nili -o app -lname`. Only link inputs can be given: `-L` and `-l` flags,
`-Wl,` linker options, `-static`, and `.a`, `.o` or `.c` files. A `.c` file is compiled by the system's C compiler first,
with the `-I` and `-D` flags that are given. nili links most programs itself, and leaves what it can't do
to the system's C compiler, `cc` or `clang` on Windows.

An `extern func` with a body goes the other way: it is Nili code that C, or assembly, calls by its own name.
It is checked like any other function, so calling it from Nili needs no `ikwid`. C has no `str` to give it,
so it takes a `*u8` and a length instead.

```
extern func kmain(info: *u8) -> u32 {
    return 0;
}
```

`nili build seal.nili -o libseal.so --lib` makes a library of such functions, for C, C++, Python and all else that can load
one: a `.so`, on Windows a `.dll` with the `.lib` for its linker, on macOS a `.dylib`. It holds the `extern func`s with a
body of the file and of the modules it imports from its own project, and nothing else can be seen from outside. The `.h`
next to it declares them, with their structs and the comments above them. No `main` is needed, and `--target` works
too. In a project `nili build --lib` makes `build/libname.so`.

```
// adds two numbers
extern func seal_add(a: int, b: int) -> int {
    return a + b;
}
```

```python
import ctypes
seal = ctypes.CDLL("./libseal.so")
seal.seal_add.argtypes = [ctypes.c_int64, ctypes.c_int64]
seal.seal_add.restype = ctypes.c_int64
print(seal.seal_add(2, 3))
```

- Globals get their values when the library is loaded. They can't wait for a thread there, Windows doesn't allow it.
- Any thread of the program can call the functions, also several at once. Globals that change then need a lock, like
  always.
- A panic ends the whole program, with its message. What can go wrong for the caller goes back as a value.
- Too deep recursion is only noticed on threads that Nili started. On others the program crashes.
- `args()` is empty, and a library can't be recorded for `nili replay`.

`extern func(i32) -> i32` is also a type: the address of a function that C can call, or that came from C. The name of any
`extern func` is a value of it, which is how callbacks are handed over. Calling through one needs `ikwid`:

```
extern func qsort(items: *u8, count: uint, size: uint, compare: extern func(*u8, *u8) -> i32);

extern func by_value(a: *u8, b: *u8) -> i32 {
    left: *i32 = ptr_from(uint(a));
    right: *i32 = ptr_from(uint(b));
    ikwid {
        return left.read() - right.read();
    }
}
```

C can call it from a thread of its own too. A callback has no captured variables, C libraries hand a `*u8` along for
that. A `union` is a struct with all its fields in the same place. A literal gives one of them, and using a field needs
`ikwid`, since only the program knows which one is there. It can't own memory, and can't be printed or compared:

```
struct Value union { whole: i64, part: float, bytes: [u8; 8] }
```

`struct Matrix align(16) { ... }` gives a struct more alignment than its fields need, up to 16.

Globals can be shared the same way. `extern mut name: T = value;` is a global with the C symbol `name`, which C,
assembly or a boot loader may read and write behind Nili's back, so the optimizer never folds it. With no value,
`extern mut name: T;` only declares it, for a symbol defined in C, in assembly or by the linker script. Neither
can own memory, since nothing would drop it. Nili cannot know what the other side does with it, so reading or
changing one needs `ikwid`, like calling an extern function.

```
extern mut limine_base_revision: [u64; 3] = [0xf9562b2d5c95a6c8, 0x6a7b384944536bdc, 3];
extern mut kernel_end: u8;
```

### nili bind

`nili bind` writes all of that by itself, from the headers of a library:

```
nili bind raylib.h
```

It makes `raylib.nili` with the functions, structs, unions, enums, constants and variables of the header, ready for
`import raylib;`. A header that is no file here is looked for where C looks, `-I` and `-D` work like for a C compiler, `-o`
gives the module another name, and several headers go into one module. It needs `clang`, but only for this: a program
that uses the module doesn't.

The module has what the named headers declare, with the headers below their directory and the ones they include in
quotes, and every type those need. Names stay as they are in C, and get a `_` behind them when Nili has the word already.
What has no name in C is named after its place: the first union without a name in `struct event` is the field `anon0`, of the
type `event_anon0`.

- A `char *` or `void *` is a `*u8`, so a text can go there. A struct whose fields the header doesn't show is an empty one, for
  pointers to it.
- The fields of a struct are zero when a literal leaves them out, like in C: `raylib.Vector3 { y: 1.0 }`.
- A bit field `ready` is read with `x.ready()` and written with `x.set_ready(true)`.
- `#define` constants have the type they have in C, numbers, texts and structs.
- `static inline` functions are in no library. They go into a second file, `raylib_inline.c`, which is a link input like
  any other. Without such functions there is no such file.

What Nili has no way to say is listed at the end of the module, with the reason: macros with arguments, and functions that take
a `long double` or other numbers Nili doesn't have. C++ headers can't be read. The module fits the system it was made on. Most
are the same everywhere, but a header can say something else on each, so make one there when in doubt.

## Raw pointers

A `*T` is an address and nothing more. Nili does not know what is there, so reading and writing need `ikwid`:

```
ikwid func clear_screen() {
    screen: *u16 = ptr_from(0xb8000);
    for i in 0..80 * 25 {
        screen.offset(i).write(0x0720);
    }
}
```

- `ptr_from(address)` turns a `uint` into the pointer type the result goes to.
- `ptr_to(x)` is the address of a variable, a field or an item, like `ptr_to(tss)` for a table the cpu reads.
  It needs no `ikwid`, using the pointer does. Nothing keeps `x` alive for it, so a pointer to a local is
  only good until its function returns.
- `uint(p)` is the address of a pointer, and `uint(f)` is where function `f` starts, `uint(module.f)` for one from an
  import.
- `p.offset(n)` moves `n` items forward, or back for a negative `n`. It only does arithmetic and needs no
  `ikwid`. `uint(p.offset(1)) - uint(p)` is the size of the item.
- `p.read()` and `p.write(value)` need `ikwid`. They are volatile, so each one happens exactly where it is
  written, the way a device register needs it.
- `str_from(p, n)` is the `n` bytes at a `*u8` as a `str`. Nothing is copied, so it needs no heap, and the `str` changes
  when the bytes do. The bytes have to be UTF-8, `n` can't be negative, and they have to stay where they are for as
  long as the `str` is used. Nili checks none of it, so it needs `ikwid`. `String.from(...)` of it is a copy to keep.
- `slice_from(p, n)` is the same for any `*T`, the `n` items there as a `[]T`. It goes straight into a call or a `for`, not
  into a variable, and its indexes are checked against `n`.
- `p.copy_from(q, n)` copies `n` items from `q` to `p`, which may overlap. It needs `ikwid`, and it is a plain copy, not
  a volatile one.
- The item can't own memory, because nothing would free it.
- On a pointer to a struct, `p.x` is a pointer to the field, so `p.x.read()` reads it and `p.x.write(v)`
  writes it. Assigning `p.x = v` is an error, because it would hide that memory is written.

### Atomics

A pointer to an integer can change it in one step that no other core or interrupt gets into the middle of. All of these
need `ikwid`:

| | |
|---|---|
| `p.atomic_load()`, `p.atomic_store(v)` | reads or writes it |
| `p.atomic_swap(v)` | writes `v` and gives what was there |
| `p.atomic_add(v)`, `p.atomic_sub(v)` | changes it, going around on overflow, and gives what was there before |
| `p.atomic_and(v)`, `p.atomic_or(v)`, `p.atomic_xor(v)` | the same for bits |
| `p.atomic_cas(old, new)` | writes `new` only when `old` is there, and gives whether it did |

```
mut lock: u32 = 0;

ikwid func take() {
    while !ptr_to(lock).atomic_cas(0, 1) { }
}

ikwid func give() {
    ptr_to(lock).atomic_store(0);
}
```

Every core sees all of them in the same order, and what is written before one is there for whoever sees it. There is no
weaker order to ask for and no fence of its own. The address has to be a multiple of the size of the integer.

## Inline assembly

```
ikwid func outb(port: u16, value: u8) {
    asm("outb $1, $0", "{dx},{al}", port, value);
}

ikwid func read_cr3() -> u64 {
    cr3: u64 = asm("movq %cr3, $0", "=r");
    return cr3;
}

// eax is the result, ebx, ecx and edx go to the places
ikwid func cpuid(leaf: u32, b: &mut u32, c: &mut u32, d: &mut u32) -> u32 {
    return asm("cpuid", "={eax},={ebx},={ecx},={edx},{eax},{ecx}", &mut *b, &mut *c, &mut *d, leaf, u32(0));
}
```

`asm` needs `ikwid`. The first two arguments are string literals: the code, in AT&T syntax on x86_64, and the
constraints in LLVM's form, one per value and comma separated:

- `"=r"` is the result, in a register. `asm` has a result only when it goes somewhere with a type, like
  `x: u64 = asm(...)`, and then the first `=` constraint is the result.
- Every other `=` constraint writes to a place, given as `&mut place` right after the constraints, in order.
  `"=&r"` keeps an output off the registers of the inputs, for code that writes it before it reads them all.
- `"r"`, `"{dx}"`, `"i"` and the like take the values after that, in order. `"0"` puts a value in
  the same register as the result.
- `"~{memory}"` and `"~{rax}"` say what the code clobbers.
- `$0`, `$1`, ... in the code are the outputs and then the values, and `$$` is a plain `$`.

The values and the result are numbers, `bool`, `char` or raw pointers. Assembly is never moved or dropped by
the optimizer. Bad assembly is an error at the line of the `asm`.

An `ikwid { }` block at the top of a file that holds only `asm("...")` calls with the code alone is assembly for
the whole program, outside any function. It is the place for interrupt entry points and anything else that needs
to control every instruction. What it defines is reached with `extern func` and `extern mut` declarations.

```
ikwid {
    asm(".globl isr_divide");
    asm("isr_divide:\n pushq $0\n pushq $0\n jmp isr_common");
}

extern func isr_divide();
```

## Freestanding builds

```
nili build kernel.nili -o kernel.o --freestanding [--target x86_64|aarch64|riscv64]
```

This makes an object for a kernel to link, with no libc and no C `main`. Export the entry point with an
`extern func` that has a body, and call it from the boot code. Without `--target`, the object is for the cpu
the compiler runs on.

- **Panics.** The program must have an `ikwid func panic(message: str)`. Every panic goes there, including
  overflow and out of bounds indexes. If it returns, the program stops in a loop.
- **The runtime core.** `String`, `Vec`, `Map`, `Box`, `to_string`, `parse_int` and `parse_float` work, from
  a runtime written in Nili that is built into the object. Only what the program uses ends up in it.
  Float text comes out exactly like in a normal build.
- **No os.** `print`, `read_line`, `read_file`, `write_file`, `arg` and `arg_count` need an os, and using them
  is an error at the line that does. Overriding `print` with an `ikwid func print` works.
- **What the kernel gives.** Like any freestanding C code, the kernel provides `memcpy`, `memmove`, `memset`
  and `memcmp`, which the compiler may call. Code that uses the heap also needs `malloc`, `realloc` and `free`.
- **Globals.** Nothing runs before the entry point, so globals need values the compiler can work out, like
  numbers, text and arrays of them, `[0; 4096]` included. Other top level code is an error, which names the
  globals that would need it.
- **Code generation.** The target is `<cpu>-unknown-none-elf`, as position independent code with no red zone.
  The float and vector registers are left alone, so interrupts can't clobber anything: no SSE on x86_64, no
  FP or NEON on aarch64, and only `rv64imac` on riscv64. Floats then go through software, which needs
  `libgcc` or `compiler-rt` built for the kernel. On aarch64, memory is only read and written on aligned
  addresses, which works before the MMU is on.

## ikwid

`ikwid { ... }` and `ikwid func` mark code that nili can't check:

- calls to `extern` functions that have no body
- `from_c`, `str_from` and `slice_from`
- `as_ptr()` on a `Vec`, a `String` or a `str`
- `read()`, `write()`, `copy_from()` and the atomics of a raw pointer
- `asm`

An `ikwid func` can also replace a builtin, like `print` or `panic`, for the whole program. Replacing a builtin
without `ikwid` is an error.

## The compiler

```
nili build app.nili -o app [-O0..-O3] [-g] [--trace] [--march=native] [-Ldir -lname -Wl,opt -static lib.a...]
                                           build a program
nili build app.nili -o app --target windows  build it for another system, see below
nili build seal.nili -o libseal.so --lib       a library for C, Python and others, see [Talking to C](#talking-to-c)
nili build k.nili -o k.o --freestanding [--target cpu]
                                           build an object for a kernel
nili run [--trace] app.nili [args...]      build it, run it with the args and give back its exit code
nili check [--json] app.nili               only check it, -c does the same
nili test [--json] app.nili [name]         run every func test_name() in it, or those with name in theirs
nili test --coverage[=lcov.info] app.nili  and say which lines no test ran
nili bench [--json] app.nili [name]        how long every func bench_name() takes
nili bench --against=old.json app.nili     next to what an earlier --json said
nili profile app.nili [args]               run it and say in which functions the time went
nili -t | -p | -i | -l app.nili            show the tokens, the tree, the ir or the llvm ir
nili fmt [--check] files...                lay the files out, or only say which ones are not
nili lsp                                   a language server for editors, on stdin and stdout
nili mcp                                   a model context protocol server for coding agents
nili docs                                  the language guide for agents, docs/llms.txt
nili docs json                             every pub function and type of std.json, std lists the modules
nili docs name                             the same for a package of the project, and . for the project itself
nili docs --html [out]                     pages about the project, into build/docs
nili outline app.nili                      its declarations without bodies, with line numbers
nili info app.nili 12:5                    the type of the name at line 12, byte 5, and where it is declared
nili new name                              a project set up for coding agents
nili skill                                 the skill for coding agents, put into this project
nili add <name|url|directory>[@version]    put a package into nili.toml and fetch it, see Packages
nili remove <name>                         take it out again
nili update [name] [--check]               the packages at their newest versions
nili tree                                  which package needs which
nili search [word]                         the packages that are listed, or those about word
nili get [dir]                             fetch the packages dir/nili.toml lists, see Packages
nili install [name|url|directory]          build a program and put it where the shell finds it, see Programs
nili uninstall <name>                      take it away
nili publish ["what it is"]                put the package here on the list, or its new version
nili debug app.nili [args]                 run it in gdb or lldb, stopped at the first line of main
nili debug --json app.nili                 build it for the debugger of an editor and say how to start that
nili replay crash.rec app.nili             run it again on what NILI_RECORD kept, see Panics
nili caps [--json] [--deny list] app.nili  what outside the program it can reach, see below
nili --version
```

A build optimizes like `-O3` unless told otherwise. `-O0` builds about four times faster and keeps every
check, so it suits trying things out. A kernel object is always built at `-O2`. The runtime is compiled once
and kept in `$XDG_CACHE_HOME/nili` (or `~/.cache/nili`, and `%LOCALAPPDATA%` on Windows), so later builds and
`nili run` only link it. Up to 256 built programs are kept there as well, so building one again that has not changed only
links it too.

Boxes of up to 256 bytes come from blocks the program keeps for reuse, except in a kernel and at `-O0`.
That memory serves later boxes of the same size and goes back to the system when the program ends. Tools that watch
`malloc`, like valgrind, see every box in a program built with `-O0`.

`--march=native` builds for the cpu of this machine. Code with many numbers can get faster, but the program may not
start on an older cpu, so leave it out for one that you give to others.

`-g` adds DWARF debug info, so gdb and lldb can stop at a line of the nili source, step through it, show a
backtrace with file and line, and print the variables that can be seen there and the globals. Use it with `-O0`,
otherwise lines and variables get optimized away. Functions are named `nili.name` in the debugger, `break app.nili:12`
works too. On macOS the object file stays next to the program as `app.o`, lldb reads the debug info from there.

`nili bench app.nili` runs every top-level `func bench_name()` for about a second and says how long one run takes, the
middle of up to 100 samples, and how far they lie apart:

```nili
import std.bench;

func fib(n: int) -> int {
    return if n < 2 { n } else { fib(n - 1) + fib(n - 2) };
}

func bench_fib() -> int {
    return fib(bench.hide(20));
}

func main() {}
```

```
bench_fib  21.1 us +- 96.7 ns
```

What a bench returns counts as used, so nothing of the work is left out. `bench.hide(20)` keeps the compiler from working
out the answer ahead. Data that should not be part of the time goes into a global. `nili bench --json app.nili > old.json`
keeps the numbers and `nili bench --against=old.json app.nili` says what got faster or slower since. A difference below 3%
or within what the samples differ by is called the same.

`nili profile app.nili` runs the program, looks about every millisecond in which function each thread is and says it when
the program ends, on stderr. Ctrl c ends a server the same way, with the report:

```
ran for 0.73 s, looked 688 times. own is the time in the function itself, all with what it calls
      own            all
 78.8%   779 ms  78.8%   779 ms  fib
 20.2%   200 ms  20.2%   200 ms  time.sleep
  0.0%     0 ms  73.5%   727 ms  main
```

Waiting counts as well, only threads with nothing to do are left out. The program is built as always, plus a note in every
function that it runs, so one that mostly calls tiny functions gets slower, up to twice. `--stacks=out.txt` writes the ways
that led to each function, one per line with a count, what speedscope.app and flamegraph.pl make pictures of. `--json`
gives the report as json. Windows only looks every 16 ms.

`nili build app.nili -o app --target windows` builds the program for windows, wherever nili runs. The targets are `linux`,
`linux-arm`, `macos` and `windows`, on x86-64 and for `linux-arm` and `macos` on arm64, and nothing else has to be
installed for them. In a project `nili build --target macos` makes `build/name-macos`. Such a program takes nothing from the
machine it is built on, so `--target linux` on a new linux also gives one that runs on older ones, back to glibc 2.28 or
so. nili knows the functions of the c library, and on windows those of `kernel32` and `ws2_32`. Other libraries have to be
there for that system: `-Ldir -lname`, a `.a` or a `.o`. A `.c` file has to be compiled before. With `SDKROOT` set to the
sdk of a mac, frameworks work too.

`nili docs --html` makes pages about a package for those who use it: its `README.md`, and for each module everything that
is `pub`, with the comments right above it. A comment at the top of a file is about the module. Comments and the README
can use `code`, **bold**, links, lists, tables and code blocks. Types link to where they are told about, and a search box
finds every name. The pages need no server and nothing from the net, so `build/docs` can be opened as it is or put on
any site. Files in `tests`, `examples` and `bench` are left out.

`nili debug app.nili` does all of it: it builds the program that way and opens it in gdb, or lldb on macOS, stopped at the
first line of `main`. What comes after the file are arguments of the program. `NILI_DEBUGGER` names another gdb or lldb.
Values look like `print` shows them:

```
(gdb) info locals
ages = {"ann": 40}
shape = Rect(1, 2)
boss = Some(Person { name: "ann", tags: ["a", "b"] })
```

For an editor or a debugger you start yourself, `nili debug --views > views.py` gives the file that does this. gdb loads it
with `source views.py`, lldb with `command script import views.py`, and both can do so from their init file.

A panic stops in the debugger after its message, in `nili_panicked`, and a few frames further up is the line it is about.

In VS Code, F5 does all this with the [extension](https://marketplace.visualstudio.com/items?itemName=nili-lang.nili). Another
editor that speaks the debug adapter protocol asks `nili debug --json app.nili`, which builds the program and prints

- `adapter`, the command to start and talk to: gdb from version 14 on, or `lldb-dap`
- `program`, and `launch` with what else belongs into the `launch` request
- `tty`, only for gdb: two more arguments of `adapter`, the last one with the name of a terminal behind it, like `/dev/pts/3`.
  The program reads and prints there
- `files`, to delete when the program has ended

Errors show the line with a caret under the problem. Most of them also have a `help:` line that says how to fix
it. A syntax error doesn't hide the next ones: the parser goes on at the next line that starts at column 1.

A program that passes the checks can still get warnings, which never stop a build: a local variable that is never
used, a `mut` variable that never changes, a statement after `return`, `break` or `continue`, and a call whose
`Result` nobody looks at, since its error would get lost. `_ = save();` says that ignoring it is fine. A name that
starts with `_` is never called unused. The std modules get none.

`nili check --json` prints `{"ok":false,"errors":[{"file":..,"line":..,"column":..,"message":..,"help":..}],"warnings":[...]}`,
with line 0 for an error that is not at a place in a file, like a file that can't be read. The warnings have the
same fields as the errors.

`nili caps app.nili` reports five capabilities reachable from `main` or startup: `files` (`read_file`,
`write_file`, `std.fs`), `network` (`std.http`, `std.net`, `std.tls`), `programs` (`os.run`, `os.shell`), `environment` (`os.env`) and
`unchecked`, an `ikwid` block or function, which can do anything C can. For each it
shows one shortest chain of calls from `main` and where it happens, like
`programs     main -> tool -> os.run, app.nili:17:14`. `--deny network,programs` makes it exit with 1 when the
program reaches one of those, so a script or an agent can hold a program to it, and `--json` gives
`{"ok":..,"caps":[{"what":..,"denied":..,"calls":..,"file":..,"line":..,"column":..}]}`. Only the program's own
files count. A function stored as a func value counts as called wherever a func value is called. The answer is
what the code can reach, not what one run does.

`nili test` discovers top-level `func test_name()` definitions without parameters or type parameters, regardless
of indentation or line breaks. It builds a separate entry point without renaming the file's `main` and runs each
test in a process of its own, so a panic fails only that test. `nili test app.nili parse` runs only the tests with
`parse` in their name.
It prints `ok` or `FAIL` for each test, with the output of the ones that failed, and exits with 1 when one did.
A test that runs longer than 10 seconds is stopped and fails, `NILI_TIME_LIMIT=60` gives it a minute and `0` no
limit. On windows the limit counts cpu time, so a test that only waits is not stopped there.
With `--coverage` it also says how many of the lines with something to do were run by a test, and which were not:

```
app.nili      72%  not run: 16-17, 38
shapes.nili   50%  not run: 6, 12-13, 22
all           63%
```

The program's own files count, without std, packages and the tests themselves. A test that is stopped for taking too long
leaves nothing behind. `--coverage=lcov.info` writes the lines into that file too, in the format of lcov, which editors,
codecov and genhtml read, and `--json` puts them under `coverage`.

`assert` says what it checked, and when that was a comparison, the value on each side:

```
FAIL test_add
    panic at app.nili:6:5: assert failed: add(2, 2) == 5
      left:  4
      right: 5
```

The message in `assert(cond, message)` is only made when `cond` is false. Both sides are worked out once. A value
that `print` can't show is left out. A program with an `assert` function of its own keeps it. In a freestanding
build `assert` puts its text together on the heap.

`--json` gives `{"ok":..,"errors":[..],"tests":[{"name":..,"ok":..,"code":..,"stdout":..,"stderr":..}]}`.

`nili mcp` speaks the Model Context Protocol on stdin and stdout, one JSON message a line. Its tools are
`nili_check`, `nili_run` (with `args` and `input`), `nili_test`, `nili_format`, `nili_docs` (with an optional
`module`), `nili_outline`, `nili_info` (with `line` and `column`), and `nili_caps` (with an optional `deny`).
Paths are relative to the directory it runs in. The programs it runs have the same time limit as tests.
The server offers protocol version `2025-06-18`, including when the requested version is unsupported.
`tools/list` advertises required fields and their types; invalid arguments return JSON-RPC error `-32602`,
not a tool execution result.

`nili new name` makes a directory with a `main.nili` and a test in it, an `AGENTS.md` that tells a coding agent
how to work with Nili, a `CLAUDE.md` that brings it in, an `.mcp.json` with the `nili mcp` server and a
`.claude/settings.json` hook. The hook runs `nili hook` after Claude Code edits or writes a file: it reads the
tool call on stdin, and when the file is a `.nili` with errors it prints them and exits with 2, so the model sees
them right away.

`nili skill` writes a skill, a `SKILL.md` that tells a coding agent when and how to use Nili, into the project you
are in. It goes to `.agents/skills/nili`, where Codex, OpenCode, Cursor, Gemini CLI and Copilot look, and to
`.claude/skills/nili` for Claude Code. `nili new` puts it there too. Run it again after an update of nili to get the
new one. It replaces the file, so notes of your own belong in `AGENTS.md`.

`nili fmt` puts each line inside braces at four spaces a brace and one space between tokens where it reads
well, like `x = a + -b;` and `f(a, b)`. It keeps the line breaks, comments, one blank line of a run, and how
continuation lines line up. If a token cannot be read, or the layout would change the tokens or comments, it
leaves the file alone. CLI, LSP and MCP formatting report the failure; the editor receives no edits.

`nili lsp` speaks the language server protocol, so an editor shows the errors and warnings as you type, the type or signature
of a name on hover, jumps to where a name is declared, completes names, fields, methods and modules, shows the
parameters of the call you are in, lists where a name is used, outlines the file and formats it. It works on Linux, macOS
and Windows.

It also gives a name a new one everywhere: in f strings, in `Point { x }`, in the impls of a trait and in the other files
of the project. Before it answers it reads the program again with the new name, and if any name would mean something else
than before, or a use is in a macro or in generic code nothing calls, it says so and changes nothing.

VS Code has an [extension](https://marketplace.visualstudio.com/items?itemName=nili-lang.nili) for it, search for `nili`
there. In others, point the editor's LSP client at `nili lsp` for `*.nili` files. In Neovim:

```
vim.lsp.config('nili', { cmd = { 'nili', 'lsp' }, filetypes = { 'nili' }, root_markers = { '.git' } })
vim.lsp.enable('nili')
```
