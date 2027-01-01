# Structs, enums and match

## Structs

A struct puts named values together. Making one gives every field:

```nili
struct Point {
    x: float,
    y: float,
}

func main() {
    mut p = Point { x: 1.0, y: 2.0 };
    p.x += 4.0;
    print(p.x, p.y);
}
```

```output
5.0 2.0
```

A field can have a default value, then a literal may leave it out. `P { x, y }` takes the fields from variables with
the same names, and `..p` takes what is not written from another struct:

```nili
struct Window {
    title: str,
    width: int = 800,
    height: int = 600,
}

func main() {
    title = "Nili";
    small = Window { title, width: 320 };
    tall = Window { height: 900, ..small };
    print(small);
    print(tall);
}
```

```output
Window { title: "Nili", width: 320, height: 600 }
Window { title: "Nili", width: 320, height: 900 }
```

## Methods

Functions that belong to a type go in an `impl`. The first parameter says what a method does with the value:

- `&self` only looks at it.
- `mut self` changes it in place, so the caller's variable has to be `mut`.
- `self` takes it. That matters for values that own memory, see [chapter 5](05-ownership.md).

A function without `self` is called on the type, like `Point.new` here:

```nili
struct Point {
    x: float,
    y: float,
}

impl Point {
    func new(x: float, y: float) -> Point {
        return Point { x: x, y: y };
    }

    func length_squared(&self) -> float {
        return self.x * self.x + self.y * self.y;
    }

    func move_by(mut self, dx: float, dy: float) {
        self.x += dx;
        self.y += dy;
    }
}

func main() {
    mut p = Point.new(3.0, 4.0);
    print(p.length_squared());
    p.move_by(1.0, 1.0);
    print(p.x, p.y);
}
```

```output
25.0
4.0 5.0
```

## Enums

An enum is a value that is one of a few variants. Each variant can carry values of its own:

```
enum Shape {
    Circle(float),
    Rect(float, float),
    Empty,
}
```

`match` looks at which variant a value is and takes the values out of it. It has to handle every variant, so
adding one later shows you every place that needs to know:

```nili
enum Shape {
    Circle(float),
    Rect(float, float),
    Empty,
}

func area(s: Shape) -> float {
    match s {
        Shape.Circle(r) => { return 3.14 * r * r; }
        Shape.Rect(w, h) => { return w * h; }
        Shape.Empty => { return 0.0; }
    }
}

func main() {
    print(area(Shape.Circle(1.0)));
    print(area(Shape.Rect(2.0, 3.0)));
    print(area(Shape.Empty));
}
```

```output
3.14
6.0
0.0
```

`_` matches anything, for the variants you do not care about. In a variant, `_` skips one value:

```nili
enum Shape {
    Circle(float),
    Rect(float, float),
    Empty,
}

func is_wide(s: Shape) -> bool {
    match s {
        Shape.Rect(w, _) => { return w > 10.0; }
        _ => { return false; }
    }
}

func main() {
    print(is_wide(Shape.Rect(20.0, 1.0)), is_wide(Shape.Empty));
}
```

```output
true false
```

Patterns go inside patterns. A number, text or `true` fits only itself, a name takes whatever is there, a struct is
taken apart by its fields, and `if` adds a condition:

```nili
struct Point {
    x: int,
    y: int,
}

func describe(p: Option[Point]) {
    match p {
        Some(Point { x: 0, y: 0 }) => print("the middle"),
        Some(Point { x, y }) if x == y => print("on the diagonal at", x),
        Some(Point { x, .. }) => print("somewhere at x", x),
        None => print("nowhere"),
    }
}

func main() {
    describe(Some(Point { x: 0, y: 0 }));
    describe(Some(Point { x: 3, y: 3 }));
    describe(Some(Point { x: 5, y: 1 }));
    describe(None);
}
```

```output
the middle
on the diagonal at 3
somewhere at x 5
nowhere
```

`match` still makes sure that every value has an arm, also deep inside. An arm with a condition doesn't count,
since the condition may be false.

A name with a capital letter is never new: it is a variant, or a constant to compare with. `keys.UP` is one of another
module:

```nili
FREEZING = 0;
BOILING = 100;

func water(degrees: int) -> str {
    return match degrees {
        FREEZING => "about to freeze",
        1..BOILING => "wet",
        BOILING => "about to boil",
        _ => "not water",
    };
}

func main() {
    for degrees in [0, 20, 100, 140] {
        print(water(degrees));
    }
}
```

```output
about to freeze
wet
about to boil
not water
```

Lists have patterns too. `[a, b]` fits a list of just two items, and `..` stands for any number of them. A name right
after it is a slice of what is there:

```nili
func run(words: Vec[String]) {
    match words {
        ["add", what] => print("adding", what),
        ["say", ..rest] => print(len(rest), "words"),
        [other, ..] => print("what is", other),
        [] => print("say something"),
    }
}

func main() {
    run("add milk".split(" "));
    run("say hello to the seal".split(" "));
    run("dance".split(" "));
}
```

```output
adding milk
4 words
what is dance
```

A name with `mut` is the place in the value, so changing it changes what was matched:

```nili
struct Seal { name: String, fish: Option[int] }

func main() {
    mut ada = Seal { name: String.from("ada"), fish: Some(3) };
    if let Some(mut fish) = ada.fish {
        fish -= 1;
    }
    print(ada);
}
```

```output
Seal { name: "ada", fish: Some(2) }
```

A `match` is also a value. Each arm gives what comes after its `=>`, or the last thing in its block when that has
no `;`. The same goes for `if` and `if let`. A side may also leave with `return` instead of giving a value:

```nili
func size(n: int) -> String {
    word = match n {
        0 => "nothing",
        1..=9 => "a few",
        _ => {
            print("that is a lot");
            "many"
        }
    };
    return f"{n} is {word}";
}

func double(n: Option[int]) -> int {
    x = if let Some(x) = n { x } else { return 0; };
    return x * 2;
}

func main() {
    print(size(3));
    print(size(50));
    print(double(Some(4)), double(None));
}
```

```output
3 is a few
that is a lot
50 is many
8 0
```

## Generic types

Structs and enums can take types too. `Option[T]` and `Result[T, E]`, which come with the language, are
enums like this one:

```nili
struct Pair[A, B] {
    first: A,
    second: B,
}

impl Pair[A, B] {
    func swap(self) -> Pair[B, A] {
        return Pair { first: self.second, second: self.first };
    }
}

func main() {
    p = Pair { first: 1, second: "one" };
    q = p.swap();
    print(q.first, q.second);
}
```

```output
one 1
```

## Traits

A trait is a list of methods a type can promise to have. `impl Shape for Rect` keeps that promise for `Rect`. A method
with a body in the trait is there for every type that does not write its own:

```nili
trait Shape {
    func area(&self) -> float;
    func describe(&self) -> String {
        return f"a shape of {self.area():.1}";
    }
}

struct Rect { w: float, h: float }
struct Circle { r: float }

impl Shape for Rect {
    func area(&self) -> float { return self.w * self.h; }
}

impl Shape for Circle {
    func area(&self) -> float { return 3.14 * self.r * self.r; }
    func describe(&self) -> String { return String.from("a round one"); }
}

func bigger[T: Shape](a: &T, b: &T) -> bool {
    return a.area() > b.area();
}

func main() {
    print(bigger(&Rect { w: 2.0, h: 3.0 }, &Rect { w: 1.0, h: 1.0 }));

    shapes: Vec[Shape] = Vec.from([Rect { w: 2.0, h: 3.0 }, Circle { r: 1.0 }]);
    for s in shapes {
        print(s.describe());
    }
}
```

```output
true
a shape of 6.0
a round one
```

`[T: Shape]` is for a function that works with any one type that is a shape. `Shape` on its own is a type for values
that can be any of them, so one list can hold rects and circles.

Operators are traits as well. `impl Add` gives a type its `+`, and `Sub`, `Mul`, `Div` and `Rem` do the others. Both
sides are only lent:

```nili
struct Vector { x: float, y: float }

impl Add for Vector {
    func add(&self, o: &Vector) -> Vector {
        return Vector { x: self.x + o.x, y: self.y + o.y };
    }
}

impl Mul for Vector {
    func mul(&self, by: float) -> Vector {
        return Vector { x: self.x * by, y: self.y * by };
    }
}

func main() {
    a = Vector { x: 1.0, y: 2.0 };
    b = Vector { x: 3.0, y: 0.5 };
    print((a + b) * 2.0);
}
```

```output
Vector { x: 8.0, y: 5.0 }
```

`Show` is a trait that `print` uses. Write `impl Show for Rect` with a `func show(&self) -> String`, and `print` shows a
`Rect` your way. `Eq` does the same for `==`, and `Ord` for `<`.
