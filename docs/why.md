# Why Nili

Nili is memory safe without a garbage collector and without lifetimes. It does this with one rule:

**a reference can't outlive what it looks at.**

You can pass `&x` or `&mut x` to a function, keep it in a variable while you work with it, or give one back. It can't be
stored in a struct, a `Vec` or a `Box`.

That one rule removes a whole layer of the language.

- **No lifetimes.** What a reference looks into is always in the same function, or came in through a reference
  parameter. A method gives back what is in `self`, other functions what is in their arguments, so there is nothing
  to say with an `'a`. With two reference parameters the caller leaves both alone, unless the function says which one it
  gives back: `-> &Item from items`.
- **A small borrow checker.** It looks at one function at a time, and its errors point at the exact place:

  ```
  error: cannot borrow 'p' as mutable while it is also borrowed
   1 |     p.set(&p.x);
     |           ^
     = help: one call can change 'p' or look at it, not both, copy what it reads into a variable first
  ```

- **No garbage collector and no reference counting.** Every value that owns memory has exactly one owner. Giving
  it to someone else moves it, and the owner frees it when its block ends. A `defer` runs then too.

## Owning and lending

`String`, `Vec`, `Map`, `Box`, and structs, enums and arrays that hold any of these own memory. Passing or
assigning one moves it, and the old name can't be used again until it gets a new value:

```
s = String.from("hi");
t = s;
print(s);   // error: use of moved value 's'
```

To let a function only look at a value, lend it:

```
func count(text: &String) -> int { ... }

n = count(&s);   // s is still yours
```

Text gets one more convenience. A `String` given to a `str` parameter is lent automatically, as long as the
function only reads the `str`. Nili finds out by itself which functions keep their `str`, including functions
that hand it on to another function:

```
func shout(text: str) { print(text); }

owned = String.from("hello");
shout(owned);   // lent, owned is still usable
```

A plain value with nothing to free, like an `int` or a struct of numbers, is copied instead of moved.

## ikwid: the one way out

Some things can't be checked: calling C, reading raw memory, handing out pointers into a `Vec`. Nili doesn't
hide them, and it doesn't forbid them either. It asks you to say so:

```
extern func getenv(name: str) -> *u8;

ikwid func home() -> String {
    return from_c(getenv("HOME"));
}
```

`ikwid` stands for "I know what I'm doing". It goes on a block (`ikwid { ... }`) or on a whole function
(`ikwid func`). Outside of it, calling an `extern` function, `from_c`, `as_ptr()`, `asm` or reading and
writing through a raw pointer is an error:

```
error: calling extern 'getenv' needs ikwid { } or an ikwid func
   = help: nili cannot check this, wrap it in ikwid { } once you know it is safe
```

An `ikwid func` with an ordinary signature is how you build a safe wrapper. Its callers don't need `ikwid`
themselves. If something goes wrong with memory, the bug is inside an `ikwid`, so that is the only place to
look.

`ikwid func` is also how you replace a builtin. For example, `ikwid func print(...)` swaps out `print` for the
whole program.

## Errors that say what to do

Most errors come with a `help:` line that says how to fix them, and misspelled names get a suggestion:

```
error: undefined name 'cuont'
 7 |     print(cuont);
   |           ^
   = help: did you mean 'count'?
```

## What it costs

The one rule has a price. Some designs need a reference in a struct, like one pointing into another
struct, or an iterator holding on to its collection. In Nili you write these with an index, an owned value or a key
into a `std.pool`, where the key of something that was removed finds nothing. In practice it often comes out simpler, and it stays safe without any extra rules.
