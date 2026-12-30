# Programs in many files

A bigger program is split into files. The examples in this chapter are made of several files, so the book does
not build them. They work the same as everything before.

## import

Next to the main file, put `geometry/shapes.nili`:

```
pub struct Rect { w: float, h: float }

pub func area(r: Rect) -> float {
    return r.w * r.h;
}

func checked(r: Rect) -> bool {
    return r.w >= 0.0 && r.h >= 0.0;
}
```

And use it from `main.nili`:

```
import geometry.shapes;

func main() {
    r = shapes.Rect { w: 2.0, h: 3.0 };
    print(shapes.area(r));
}
```

```
$ nili build main.nili -o main
$ ./main
6.0
```

- `import geometry.shapes;` finds `geometry/shapes.nili`. Imports are always found from the main file's
  directory, whichever file has the import.
- The module is named after the last part, so its things are `shapes.area` and `shapes.Rect`.
- Only what is marked `pub` can be used from another file. Functions, structs, enums and globals can be
  `pub`. The rest stays private to the file, so `print(shapes.checked(r));` in `main` gives:

```
main.nili:5:18: error: 'checked' is not pub in shapes
 5 |     print(shapes.checked(r));
   |                  ^
```

`import geometry.shapes as g;` calls it `g` here, for when two modules have the same name or the name is long.

A `pub struct` shows all its fields. A field with `private` in front is only for the file it is in:

```
pub struct Account { owner: String, private money: int }
```

Others can still read `a.owner`, and call the functions and methods of the file, but `a.money` is an error there. They
can't write an `Account { ... }` either, so a function of the file has to make one.

## What goes in a module

An imported file only declares things: functions, structs, enums, impls, globals and its own imports. Code that
runs, other than giving globals their values, belongs to the main file. That way importing a file never does
anything by itself.

`nili build` is given only the main file. It finds the rest through the imports, so there is no list of files to
keep up to date.

## What comes along

The modules under `std` come with the compiler. `std.fs` has directories and big files, `std.time` dates, `std.regex`
patterns, `std.json`, `std.toml` and `std.csv` data, `std.log` lines about what goes on, `std.zip` and `std.gzip`
smaller files, `std.http` a server and requests, `std.websocket` messages both ways, `std.url` the parts of a link,
`std.tls` encrypted connections, `std.hash` sha-256, `std.secret` keys and ids nobody can guess, `std.term` keys and
the size of the terminal, `std.signal` ctrl c, `std.bench` measuring, `std.big` numbers without an end, `std.decimal`
exact ones for money, `std.math` and `std.random` what they say. This program takes apart a line of a log:

```nili
import std.regex;
import std.time;

func main() {
    line = "2026-12-23T14:05:09Z ada logged in";
    r = regex.new(r"^(\S+) (\w+) logged (in|out)$").unwrap();
    let Some(m) = r.find(line) else {
        print("not a line of the log");
        return;
    }
    print(m.groups[1], m.groups[2]);
    when = time.parse(line.slice(0, 20)).unwrap();
    print(when.plus(3 * time.DAY).format("%d %B %Y"));
}
```

```output
Some("ada") Some("in")
26 December 2026
```

`std.json` turns text into a struct and back. What it makes comes from the type it goes to:

```nili
import std.json;

struct Player { name: String, points: Vec[int], team: Option[String], level: int = 1 }

func load(text: str) -> Result[Player, String] {
    return json.decode(text);
}

func main() {
    p = load("{\"name\": \"Ada\", \"points\": [3, 4]}").unwrap();
    print(p.name, p.points.sum(), p.team, p.level);
    print(json.encode(&p));
    if let Err(e) = load("{\"name\": \"Bo\", \"points\": [3, \"x\"]}") {
        print(e);
    }
}
```

```output
Ada 7 None 1
{"name":"Ada","points":[3,4],"team":null,"level":1}
points.1: expected a whole number, found a text
```

`std.cli` reads the options of a program and writes its `--help`:

```nili
import std.cli;

func main() {
    mut a = cli.new("says hello");
    loud = a.flag("loud", "l", "in capitals");
    times = a.number("times", "t", "how often", 2);
    a.done();
    for _ in 0..times {
        print(if loud { "HELLO" } else { "hello" });
    }
}
```

```output
hello
hello
```

`nili docs json` prints every function of `std.json`, and `nili docs std` lists the modules.

## Macros

A function takes values. Now and then what repeats is something else: a type, a name, or a variable to assign to. A
`macro` takes those, and `name!(...)` puts its body in place before anything is checked:

```nili
macro swap(a, b) {
    old = a;
    a = b;
    b = old;
}

macro id(Name) {
    struct Name { n: int }

    impl Name {
        func next(&self) -> Name { return Name { n: self.n + 1 }; }
    }
}

id!(UserId);
id!(OrderId);

func main() {
    mut old = 1;
    mut new = 2;
    swap!(old, new);
    print(old, new);
    print(UserId { n: 4 }.next(), OrderId { n: 9 }.next());
}
```

```output
2 1
UserId { n: 5 } OrderId { n: 10 }
```

The `old` in the macro and the one in `main` are two variables, a macro never touches a name it was not given. Use a
function wherever one can do it, its errors are easier to read. `pub macro` is for other files, like `pub func`.

## A project

`nili new hello` makes a directory with a `nili.toml` in it:

```
name = "hello"
version = "0.1.0"
```

Inside it you don't name a file any more. `nili run` runs `main.nili`, `nili run -- a b` gives it arguments,
`nili build` makes the program `build/hello`, and `nili test` runs the tests of all your files.

## Packages

A package is a git repo with `.nili` files in it. Look for one in the
[list](https://github.com/nili-lang/packages) and add it:

```
$ nili search color
colors  Named colors and palettes for the terminal (v1.2.0)
$ nili add colors
colors v1.2.0 3f2c9a1e...
```

Now `import colors.palette;` is `palette.nili` of that package, and `import colors;` is its `colors.nili`.

`nili add` writes the package and its version into `nili.toml`, and the exact commit of it into `nili.lock`, together
with what the package needs itself. Keep both files in git. Whoever gets your program runs `nili get` once and has the
same code as you.

```
$ nili update
colors v1.3.0 9b1d04c7...
colors v1.2.0 -> v1.3.0
$ nili remove colors
removed colors
```

`nili update` only takes versions that are made for the same code: from `v1.2.0` to `v1.3.0`, but not to `v2.0.0`. It
tells you about that one, and `nili add colors@v2.0.0` takes it when you are ready. `nili tree` shows which package brought
which.

Is the package yours, and you want to change it and your program together? `nili add ../colors` takes it from the
directory next to you, as it is right now.

The code of a package can do what yours can. `nili caps main.nili` shows whether your program can reach files, the
network or other programs, and through which calls.

To give a package to others, push it to a public git repo with a version tag, and say what it is:

```
$ nili publish "Named colors and palettes for the terminal"
```

`nili docs --html` makes pages about it in `build/docs`: the `README.md`, and everything that is `pub` with the comments
above it. Whoever uses the package sees the same in the terminal with `nili docs colors`.

## Programs of others

A program can come from a git repo too. This builds a game and puts it where your shell finds it:

```
$ nili install nili-dive
installed nili-dive v1.0.0 as /home/you/.local/bin/nili-dive
it can reach environment, programs, unchecked code, files
$ nili-dive
```

`nili install .` does the same with the program you are writing. `nili uninstall nili-dive` takes it away again.

## More than one project

A server and its client share code, like the messages they send each other. Give each its own directory with a
`nili.toml`, and list them in one more above:

```
projects = ["server", "client", "shared"]
```

`server` and `client` now say `import shared.messages;` for the file `messages.nili` in `shared`. Packages go into this
upper `nili.toml` too, `nili add` puts them there from wherever you are, so both have the same version. In the upper
directory `nili test` tests all three and `nili build` builds both programs.

## A window from a package

[sealkit](https://www.nili-lang.org/packages/sealkit) is a package for programs with windows, buttons, lists and charts.
It draws with SDL3, so install SDL3 and SDL3_ttf first, its page says how on each system. Then, in a new project:

```
$ nili new seals
$ cd seals
$ nili add sealkit
```

The two libraries are linked into your program because the package names them in its `link`. When they are in a folder
the linker doesn't look in, like that of Homebrew, say so in your own `nili.toml`, above `[packages]`:

```
link = ["-L/opt/homebrew/lib"]
```

And this is `main.nili`:

```
import sealkit;

func main() {
    mut ui = sealkit.open("Seals", 420, 240);
    mut count = 0;
    while ui.frame() {
        ui.column(pad: 20, gap: 12);
        ui.heading("How many seals?");
        if ui.button("One more", kind: sealkit.Kind.Primary, icon: sealkit.Icon.Plus) {
            count += 1;
        }
        ui.label(f"{count} seals so far");
        ui.end();
    }
}
```

`nili run` opens the window. The loop says what is in it right now, and `button` is true in the frame it was clicked, so
the count is a plain variable. When nothing happens, the program sleeps in `ui.frame()`.
