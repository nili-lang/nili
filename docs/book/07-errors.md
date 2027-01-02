# When things go wrong

Nili has two ways to deal with something going wrong. When it is a mistake in the program, like reading past the
end of a list, the program stops. When it is something the program should expect, like a file that is not there,
a function returns a value that says so, and the caller has to look at it.

## Panics

A panic stops the program at once, with exit code 101 and a message that says where:

```nili
func main() {
    v = Vec.from([1, 2, 3]);
    print(v[1]);
    print(v[5]);
}
```

```output
2
panic at main.nili:4:12: index 5 out of bounds for length 3
```

The same happens on integer overflow, division by zero, a missing map key and an `unwrap` of nothing. `panic`
does it yourself, for things that must never happen:

```nili
func percent(part: int, whole: int) -> int {
    if whole == 0 {
        panic("percent of nothing");
    }
    return part * 100 / whole;
}

func main() {
    print(percent(1, 4));
    print(percent(1, 0));
}
```

```output
25
panic at main.nili:3:9: percent of nothing
```

In a big program the place alone doesn't say who asked for it. `nili run --trace main.nili` also shows the calls that led
there:

```
panic at main.nili:3:9: percent of nothing
  in percent
  from main.nili:10:11 in main
```

`nili test` always does that. `nili run` does it only when asked, since it costs a bit of speed.

## Option

`Option[T]` is either `Some(value)` or `None`. Functions that may have no answer return one, and `match` takes
the answer out:

```nili
func find_even(items: []int) -> Option[int] {
    for x in items {
        if x % 2 == 0 {
            return Some(x);
        }
    }
    return None;
}

func main() {
    numbers = [3, 5, 8, 9];
    match find_even(numbers[..]) {
        Some(x) => { print("found", x); }
        None => { print("none"); }
    }
    odd = [1, 3];
    print(find_even(odd[..]).is_none());
}
```

```output
found 8
true
```

When a default will do, `unwrap_or` is shorter. `unwrap` panics on `None`, so only use it where `None` would be
a bug:

```nili
func main() {
    print(parse_int("42").unwrap(), parse_int("4x2").unwrap_or(-1));
}
```

```output
42 -1
```

## Result

`Result[T, E]` is either `Ok(value)` or `Err(error)`. It is what the functions that read and write files
return, with the error as a `String`:

```nili
func main() {
    match write_file("note.txt", "remember the milk\n") {
        Ok(n) => { print("wrote", n, "bytes"); }
        Err(e) => { print(e); }
    }
    match read_file("note.txt") {
        Ok(text) => { print(text.contains("milk")); }
        Err(e) => { print(e); }
    }
    match read_file("missing.txt") {
        Ok(text) => { print(text); }
        Err(e) => { print(e); }
    }
}
```

```output
wrote 18 bytes
true
cannot open missing.txt: No such file or directory
```

## Passing it on with ?

Often a function can't do anything useful about an error and should hand it to its caller. `x?` does that: on
`Ok` or `Some` it gives the value inside, and on `Err` or `None` it returns that from the function right away:

```nili
func parse_point(text: str) -> Option[int] {
    x = parse_int(text)?;
    return Some(x * 2);
}

func sum_of_files(a: str, b: str) -> Result[int, String] {
    first = read_file(a)?;
    second = read_file(b)?;
    return Ok(len(first) + len(second));
}

func main() {
    print(parse_point("21").unwrap_or(0), parse_point("x").unwrap_or(0));
    r = write_file("a.txt", "abc");
    match sum_of_files("a.txt", "a.txt") {
        Ok(n) => { print(n); }
        Err(e) => { print(e); }
    }
    match sum_of_files("a.txt", "b.txt") {
        Ok(n) => { print(n); }
        Err(e) => { print(e); }
    }
}
```

```output
42 0
6
cannot open b.txt: No such file or directory
```

The errors do not have to be the same type. When the function gives a `String` error, `?` makes one out of any other,
the way `print` would show it. When it gives an enum, `?` puts the error into the variant that holds that type. An
`Option` has no error, so `ok_or` says what it should be:

```nili
enum LoadError {
    Missing(String),
    BadLine(int),
}

func line_of(text: str) -> Result[int, int] {
    if text == "" {
        return Err(7);
    }
    return Ok(len(text));
}

func load(names: &Vec[String], text: str) -> Result[int, LoadError] {
    mut left = names.clone();
    name = left.pop().ok_or(String.from("no names"))?;
    return Ok(line_of(text)? + len(name));
}

func main() {
    print(load(&Vec.from([String.from("ada")]), "four"));
    print(load(&Vec.from([String.from("ada")]), ""));
    print(load(&Vec.new(), "four"));
}
```

```output
Ok(7)
Err(BadLine(7))
Err(Missing("no names"))
```

When a missing value ends the work, `let` with an `else` takes the value out for the rest of the function. The `else` has to
leave:

```nili
func double(text: str) {
    let Some(n) = parse_int(text) else {
        print(text, "is not a number");
        return;
    }
    print(n * 2);
}

func main() {
    double("21");
    double("x");
}
```

```output
42
x is not a number
```

## Taking it back with undo

`?` leaves a function in the middle, and what it changed before that stays changed. Money can leave one account
and never reach the other. `undo { ... }` puts all of it back when the block fails:

```nili
struct Bank {
    balances: Vec[int],
    sent: int,
}

impl Bank {
    func take(mut self, who: int, amount: int) -> Result[int, str] {
        if self.balances[who] < amount {
            return Err("not enough money");
        }
        self.balances[who] -= amount;
        return Ok(amount);
    }

    func send(mut self, from: int, to: int, amount: int) -> Result[int, str] {
        undo {
            self.sent += 1;
            self.balances[to] += amount;
            self.take(from, amount)?;
        }
        return Ok(amount);
    }
}

func main() {
    mut bank = Bank { balances: Vec.from([100, 20]), sent: 0 };
    print(bank.send(0, 1, 30).is_ok(), bank.balances[0], bank.balances[1], bank.sent);
    print(bank.send(1, 0, 500).is_ok(), bank.balances[0], bank.balances[1], bank.sent);
}
```

```output
true 70 50 1
false 70 50 1
```

A block fails when a `?` or a returned `Err` or `None` leaves it. Everything that outlives the function goes back:
`self`, `&mut` parameters and globals, also the ones changed by functions the block calls. What was printed or
written to a file stays.

It works by copying what the block may change before it changes. One item like `self.balances[to]` is cheap, but
a method that takes `mut self`, like `take` here, could change anything, so all of `self` is copied. For a big
`self` in a hot place, change the items in the block itself.

## While you write it

`todo()` stands where code is still missing, so the rest can already build and run. `unreachable()` says that no run gets
there. Both stop the program, and a function may end with them. `dbg(x)` shows a value with its code and place on stderr and
gives it back, so it fits into the middle of an expression:

```nili
func price(kind: str, count: int) -> int {
    if kind == "fish" {
        return dbg(count * 3) + 1;
    }
    todo("prices for the rest");
}

func main() {
    print(price("fish", 4));
    print(price("ice", 1));
}
```

```output
[main.nili:3] count * 3 = 12
13
panic at main.nili:5:5: not written yet: prices for the rest
```

When reading isn't enough, `nili debug app.nili` opens the program in gdb, or lldb on macOS, stopped at the first line of
`main`. `next` goes a line further, `break app.nili:12` stops there, `info locals` (`frame variable` in lldb) shows the
variables, and they look like `print` shows them:

```
(gdb) info locals
ages = {"ann": 40}
shape = Rect(1, 2)
```

## Testing

A test is a function whose name starts with `test_`. It passes when it returns and fails when it panics, and
`assert` panics when what you give it is false:

```nili
func double(x: int) -> int {
    return x + 2;
}

func test_double() {
    assert(double(2) == 4);
    assert(double(5) == 10, "five");
}

func main() {
    print(double(2));
}
```

`nili test` runs each test on its own and leaves `main` alone. When a comparison fails, you see both sides:

```
$ nili test main.nili
FAIL test_double
    panic at main.nili:7:5: assert failed: double(5) == 10
      five
      left:  7
      right: 10
0 passed, 1 failed
```

`nili test main.nili double` runs only the tests with `double` in their name, and `nili test --coverage main.nili` also
says which lines no test ran.

## Input and arguments

`read_line()` gives the next line of input as `Some(line)`, and `None` when the input ends. To ask on the
same line, write the question with `print_inline("name: ")`, which adds no new line. `args()` gives
the arguments as a `Vec[String]`. A small `cat`:

```nili
func main() -> int {
    if let Some(path) = args().get(0) {
        match read_file(path) {
            Ok(text) => { print(text); }
            Err(e) => {
                print(e);
                return 1;
            }
        }
        return 0;
    }
    mut lines = 0;
    mut done = false;
    while !done {
        match read_line() {
            Some(line) => {
                print(line);
                lines += 1;
            }
            None => { done = true; }
        }
    }
    print(lines, "lines");
    return 0;
}
```

```output
0 lines
```

[examples/wc.nili](../../examples/wc.nili) is a longer program that reads files and input the same way.
