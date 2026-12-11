# The Nili language

This is the language as the compiler accepts it today. [why.md](why.md) explains the ideas behind it, and this
page lists the rules.

## Programs and files

A program is a main file plus the files it imports. Running it calls `func main()`, or `func main() -> int`,
whose result becomes the exit code. That result must be in `0..255`.

Statements at the top of a file run before `main` in the order they are written. This is how globals get their
values.

```
import geometry.shapes;     // finds geometry/shapes.nili next to the main file

func main() {
    print(shapes.area(2.0));
}
```

Imports are always found relative to the main file's directory. A module is named after the last part of its
path. Another file can only use what a module marks `pub`: functions, structs, enums and global variables, written
as `module.name`. An imported file can only declare things. It can hold functions, structs, enums, impls,
variables and imports, but no other statements.

## Lexical structure

- **Comments.** `//` starts a comment that runs to the end of the line.
- **Names.** Letters, digits and `_`, not starting with a digit.
- **Keywords.** `func ikwid mut if else return true false while break continue for in struct impl enum match
  defer import pub extern int uint float str bool char`.
- **Integers.** `42`, `1_000_000`, `0x1f`, `0b1010`, `0o17`.
- **Floats.** `2.5`, `1e9`, `1.5e-3`.
- **Chars.** `'a'`. Escapes are `\n \t \r \0 \' \" \\` and `\u{1f600}`, which takes one to six hex digits.
- **Strings.** `"text"`, with the same escapes.

## Types

| type | what it is |
|---|---|
| `int`, `uint`, `float` | 64 bit signed, unsigned and floating point |
| `i8 i16 i32 u8 u16 u32 f32`, and `i64 u64 f64` | sized numbers, `i64` `u64` `f64` are `int` `uint` `float` |
| `bool`, `char` | `true`/`false`, and a unicode code point |
| `str` | a read only view of text, like a string literal |
| `String` | owned, growable text |
| `[T; n]` | an array of `n` items |
| `[]T` | a read only view into an array |
| `Vec[T]` | an owned, growable list |
| `Map[K, V]` | an owned hash map, the keys are integers, `char`, `bool`, `str` or `String` |
| `Box[T]` | an owned value on the heap, recursive types go through one |
| `Option[T]`, `Result[T, E]` | `None`/`Some(x)` and `Ok(x)`/`Err(e)` |
| `&T`, `&mut T` | a reference, written only as a parameter type |
| `*T` | a raw pointer, only for talking to C |

Numbers never convert by themselves. To convert, call the target type like a function: `int(x)`, `float(n)`,
`u8(c)`, `char(65)`. Converting to `char` checks the value while the program runs.

## Variables

```
name = "nili";            // immutable
mut count = 0;            // mutable
limit: uint = 10;         // with a type
count = count + 1;        // assigns, because count is visible and mut
count += 1;               // += -= *= /= %= on numbers
```

A plain `x = value` assigns when a mutable `x` is visible. Otherwise it declares a new immutable `x`. If an
immutable `x` is already visible, it is an error. Every variable needs a value when it is declared.

## Functions

```
func add(a: int, b: int) -> int {
    return a + b;
}
```

A function that returns a value must end every path in a `return` or a `panic`. A loop never counts as one.
Parameters can't be assigned to. Functions can be called before the place where they are written.

Generic functions take type parameters in brackets. The types come from the arguments, or from where the
result goes:

```
func first[T](items: &Vec[T]) -> T { return items[0]; }
```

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

- A struct literal has to give every field.
- `&self` lends the value to the method.
- `mut self` changes the caller's variable, so that variable has to be `mut`.
- `self` takes the value, which moves it if it owns memory.

Structs and enums can be generic (`struct Pair[A, B]`, `enum Tree[T]`), and so can their impls
(`impl Pair[A, B]`). Methods can't have type parameters of their own yet.

A field of a box or reference is reached directly. When `b` is a `Box[Point]`, `b.x` means `(*b).x`.

## Expressions

From loosest to tightest:

| | operators |
|---|---|
| 1 | `\|\|` |
| 2 | `&&` |
| 3 | `==` `!=` |
| 4 | `<` `<=` `>` `>=` |
| 5 | `+` `-` |
| 6 | `*` `/` `%` |
| 7 | `-x`, `!x`, `&x`, `&mut x`, `*x` |
| 8 | calls, `a[i]`, `a[i..j]`, `a.field`, `x?` |

- **Arithmetic.** Both sides must have the same type. Overflow, division by zero and an out of range index
  stop the program (see [Panics](#panics)).
- **Comparing with `==`.** Works on numbers, `bool`, `char`, text, pointers, and enums whose variants hold
  nothing.
- **Text.** `String` and `str` compare with each other in any mix, `<` and `>` included.
- **Indexes.** An index is an `int` or a `uint`.
- **Slices.** `a[i..j]`, `a[..j]` and `a[i..]` slice an array or a slice. A slice can't be made inside a `Box`
  or a `Vec`, because they can move.
- **`x?`.** Gives the value inside a `Some` or an `Ok`. On `None` or `Err` it returns that from the current
  function, which has to return the same kind of `Option`, or a `Result` with the same error type.

## Control flow

```
if x > 0 { ... } else if x < 0 { ... } else { ... }
while running { ... }
for i in 0..10 { ... }          // 0 to 9, ..= includes the end
for c in text { ... }           // the chars of a str or String
for item in items { ... }       // an array, slice, Vec or &Vec
match shape {
    Shape.Circle(r) => { ... }
    Shape.Rect(w, _) => { ... }
    _ => { ... }
}
defer cleanup();                // runs when the block ends, however it ends
```

- `break` and `continue` work in `while` and `for`.
- A `match` has to cover every variant, or end with `_`. Matching through `&` only looks at the value, and
  owned parts are lent to the arm.
- A `defer` can't return, break, move a value or use `?`.

## Ownership

These are the rules from [why.md](why.md) in short:

- `String`, `Vec`, `Map`, `Box`, and the structs, enums and arrays that hold one own memory. Everything else is
  copied.
- An owned value moves when it is assigned, passed or returned. A moved variable can be used again once it gets a
  new value.
- A value can't be moved inside a loop body unless it gets a new value there too.
- In an `if` or a `match`, a value counts as moved if any branch that keeps going moved it.
- Moving `p.field` moves the whole variable `p`. The other fields are freed right there.
- Values can't be moved out of an index, a box or a global. Use `remove` or `pop` instead.
- `&x` and `&mut x` are only allowed as call arguments. A reference can't be kept in a variable, a struct, a
  `Vec` or an `Option`.
- In one call, a variable can be lent as `&mut` once, or as `&` any number of times, but not both.
- A `String` given to a `str` parameter is lent, unless the function keeps the `str`, for example by storing it
  or returning it. The compiler works that out for every function.
- A fresh owned value, like the result of a call, can't be read in part. Store it in a variable first.

Items that own memory can't be looped over with `for x in items` yet. Loop over the indexes instead.

## Builtins

| | |
|---|---|
| `print(a, b, ...)` | prints basic values separated by spaces, then a newline |
| `panic(message)` | stops the program, see below |
| `len(x)` | of an array, slice, `Vec`, `Map`, `str` or `String` |
| `box(x)` | puts `x` in a `Box` |
| `abs(x)`, `min(a, b)`, `max(a, b)` | on any number type |
| `to_string(x)` | any basic value as a `String` |
| `parse_int(s)`, `parse_float(s)` | `Option[int]`, `Option[float]` |
| `read_line()` | the next line of stdin without its newline, `None` at the end |
| `read_file(path)` | `Result[String, String]` |
| `write_file(path, text)` | `Result[int, String]`, the bytes written |
| `arg_count()`, `arg(i)` | the command line, `arg(0)` is the program |
| `is_null(p)` | whether a raw pointer is null |
| `from_c(p)` | a nul ended C string as a `String`, needs `ikwid` |

Methods of the builtin types:

- **`String`.**
  - `String.new()`, `String.from(s)`
  - `push(s)`, `push_char(c)`
  - `contains(s)`, `find(s) -> Option[int]`, `slice(start, end)`, `clone()`
  - `chars() -> Vec[char]`, `bytes() -> Vec[u8]`

  A `str` has the methods that only read.
- **`Vec[T]`.**
  - `Vec.new()`, `Vec.from([...])`
  - `push(x)`, `pop() -> Option[T]`, `insert(i, x)`, `remove(i) -> T`, `clear()`
  - `contains(x)`
  - `clone()`, only when the items own nothing
  - `as_ptr() -> *T`, needs `ikwid`
- **`Map[K, V]`.**
  - `Map.new()`
  - `insert(k, v)`, `remove(k) -> Option[V]`, `clear()`
  - `contains(k)`, `keys() -> Vec[K]`
  - `get(k) -> Option[V]`, only when the values own nothing
  - `m[k]` panics when the key is missing. Keys of a `String` map can be looked up with a `str`.
- **`Option` and `Result`.**
  - `is_some()`, `is_none()`, `is_ok()`, `is_err()`
  - `unwrap()`, `unwrap_or(x)`

`Vec.new()`, `Map.new()`, `None`, `Ok(x)` and `Err(e)` take their type from where they go. Write the type out
when there is nothing to take it from: `v: Vec[int] = Vec.new();`.

## Panics

These stop the program with exit code 101, and print a message with the place it happened:

- `panic(...)`
- integer overflow, and division or remainder by zero
- an index or slice out of bounds
- a missing map key
- `unwrap()` on `None` or `Err`
- an invalid `char` conversion
- `main` returning a value outside `0..255`

```
panic at app.nili:12:9: integer overflow
```

## Talking to C

```
extern func strlen(s: str) -> u64;

ikwid func c_length(s: str) -> int {
    return int(strlen(s));
}
```

An `extern func` can take numbers, `bool`, `char`, `str` and raw pointers, and can return numbers, `bool`,
`char` and raw pointers. A `str` is passed as a nul ended copy. Calling an `extern` function needs `ikwid`, and
so do `from_c` and `Vec.as_ptr()`. Libraries are linked with `nili build app.nili -o app -lname`.

## ikwid

`ikwid { ... }` and `ikwid func` mark code that nili can't check:

- calls to `extern` functions
- `from_c`
- `Vec.as_ptr()`

An `ikwid func` can also replace a builtin, like `print` or `panic`, for the whole program. Replacing a builtin
without `ikwid` is an error.

## The compiler

```
nili build app.nili -o app [-lname...]    build a program
nili -c app.nili                           only check it
nili -t | -p | -i | -l app.nili            show the tokens, the tree, the ir or the llvm ir
nili --version
```

Errors show the line with a caret under the problem. Most of them also have a `help:` line that says how to fix
it.
