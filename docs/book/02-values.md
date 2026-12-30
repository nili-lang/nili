# Values and variables

## Variables

A name gets a value with `=`. Without `mut` it keeps that value for good. With `mut` it can change:

```nili
func main() {
    name = "nili";
    mut count = 0;
    count = count + 1;
    count += 10;
    print(name, count);
}
```

```output
nili 11
```

Every variable has a type, and the compiler works it out from the value. You can write the type yourself after a
colon, which matters for numbers, because a plain `200` is an `int`:

```nili
func main() {
    small: u8 = 200;
    limit: uint = 10;
    print(small, limit);
}
```

```output
200 10
```

A variable always starts with a value. There is no "not set yet".

## Numbers

`int` is a 64 bit integer, `uint` the same without a sign, and `float` a 64 bit floating point number. For
memory layouts and file formats there are sized ones too: `i8 i16 i32 i64`, `u8 u16 u32 u64`, `f32 f64`.
`i128` and `u128` are for numbers that outgrow the 64 bits.

```nili
func main() {
    print(7 / 2, 7 % 2, 7.0 / 2.0);
    print(0xff, 0b1010, 0o17, 1_000_000);
    print(1.5e3, 0.1 + 0.2);
}
```

```output
3 1 3.5
255 10 15 1000000
1500.0 0.30000000000000004
```

Numbers never change type by themselves. `1 + 2.0` is an error, and so is adding a `u8` to an `int`. To convert,
call the type you want like a function:

```nili
func main() {
    small: u8 = 200;
    print(int(small) * 2, float(3), int(2.9), int(-2.9));
}
```

```output
400 3.0 2 -2
```

Converting a float to an integer drops what is after the point.

## Overflow

When a result does not fit in its type, the program stops instead of carrying on with a wrong number:

```nili
func main() {
    mut level: u8 = 250;
    level += 10;
    print(level);
}
```

```output
panic at main.nili:3:5: integer overflow
```

This is called a panic, and [chapter 7](07-errors.md) is about them. When going around is what you want, say
so with `wrapping_add`, `wrapping_sub` or `wrapping_mul`:

```nili
func main() {
    level: u8 = 250;
    print(wrapping_add(level, 10));
}
```

```output
4
```

## bool, char and text

`bool` is `true` or `false`, with `&&`, `||` and `!`. A `char` is one unicode character in single quotes, and
converts to and from its number:

```nili
func main() {
    ready = 3 > 2 && !false;
    print(ready, 'é', char(65), u32('a'));
}
```

```output
true é A 97
```

Text in double quotes is a `str`. It can't change, and is good for names and messages. [Chapter 6](06-collections.md)
shows `String`, which is text that can grow. Both understand the same escapes: `\n`, `\t`, `\"`, `\\` and
`\u{1f600}`.

Text with many quotes or lines goes between `"""`. The spaces the lines share are not part of it. `r"..."` takes every
`\` as it is:

```nili
func main() {
    print("""
        "Nili" means:
          a seal
        """);
    print(r"C:\new\nili");
}
```

```output
"Nili" means:
  a seal
C:\new\nili
```

## Globals

A variable written outside any function is a global. Globals get their values before `main` starts:

```nili
mut calls = 0;
greeting = "hi";

func main() {
    calls += 1;
    print(greeting, calls);
}
```

```output
hi 1
```
