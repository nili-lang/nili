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

`nili build` is given only the main file. It finds the rest through the imports, so there is no project file to
keep up to date.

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
colors  Named colors and palettes for the terminal
$ nili add colors
colors v1.2.0 3f2c9a1e...
```

Now `import colors.palette;` is `palette.nili` of that package.

`nili add` writes the package and its version into `nili.toml`, and the exact commit of it into `nili.lock`. Keep both in git. Whoever gets your program runs `nili get` once and has the same code
as you. Run `nili add colors` again to update it.

The code of a package can do what yours can. `nili caps main.nili` shows whether your program can reach files, the
network or other programs, and through which calls.
