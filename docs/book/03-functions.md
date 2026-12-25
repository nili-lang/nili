# Functions and control flow

## Functions

```nili
func add(a: int, b: int) -> int {
    return a + b;
}

func greet(name: str) {
    print("hello,", name);
}

func main() {
    greet("ada");
    print(add(2, 3));
}
```

```output
hello, ada
5
```

Parameters always have a type. A function that returns something says what after `->`, and every way through it
has to end in a `return`. Functions can be called before the place where they are written, so put them in
whatever order reads best.

A parameter can have a default value. An argument can name its parameter, so the ones in between can be left out:

```nili
func line(text: str, times: int = 1, end: str = ".") {
    for _ in 0..times {
        print(f"{text}{end}");
    }
}

func main() {
    line("one");
    line("two", 2);
    line("three", end: "!");
}
```

```output
one.
two.
two.
three!
```

A function that has more than one thing to give back puts them in parentheses, a tuple. `let` takes it apart:

```nili
func divide(a: int, b: int) -> (int, int) {
    return (a / b, a % b);
}

func main() {
    let (whole, rest) = divide(17, 5);
    print(whole, rest);
    both = divide(9, 2);
    print(both, both.0);
}
```

```output
3 2
(4, 1) 4
```

## if

`if` needs a `bool`, there is no "truthy" number. The braces are always there, so there is no doubt where a
branch ends:

```nili
func sign(x: int) -> str {
    if x > 0 {
        return "positive";
    } else if x < 0 {
        return "negative";
    } else {
        return "zero";
    }
}

func main() {
    print(sign(5), sign(-2), sign(0));
}
```

```output
positive negative zero
```

## Loops

`while` runs while its condition holds. `for` walks over a range, or over the items of something that has
items. `a..b` stops before `b`, and `a..=b` includes it:

```nili
func main() {
    mut n = 1;
    while n < 100 {
        n *= 3;
    }
    print(n);

    mut total = 0;
    for i in 1..=10 {
        total += i;
    }
    print(total);

    for c in "abc" {
        print(c);
    }
}
```

```output
243
55
a
b
c
```

`break` leaves a loop and `continue` goes to the next round:

```nili
func main() {
    for i in 0..10 {
        if i % 2 == 0 {
            continue;
        }
        if i > 6 {
            break;
        }
        print(i);
    }
}
```

```output
1
3
5
```

A range can take steps, also down. A loop inside a loop can be left together with the outer one when that has a name:

```nili
func main() {
    for i in 10..0 step -4 {
        print(i);
    }
    search: for a in 2..50 {
        for b in 2..=a {
            if a * b == 391 {
                print(a, "times", b);
                break search;
            }
        }
    }
}
```

```output
10
6
2
23 times 17
```

## defer

`defer` runs a call when the block it is in ends, however it ends: at the closing brace, at a `return` or at a
`break`. It keeps setup and cleanup next to each other:

```nili
func work(fail: bool) -> int {
    print("open");
    defer print("close");
    if fail {
        return 1;
    }
    print("working");
    return 0;
}

func main() {
    work(false);
    work(true);
}
```

```output
open
working
close
open
close
```

## Generic functions

A function can work for many types. The types go in brackets after the name, and the compiler fills them in from
the arguments:

```nili
func larger[T](a: T, b: T) -> T {
    if a > b {
        return a;
    }
    return b;
}

func main() {
    print(larger(3, 9), larger(2.5, 1.0), larger('a', 'z'));
}
```

```output
9 2.5 z
```

Most of the time you will not need your own: `min`, `max` and `abs` already work on every number type.
