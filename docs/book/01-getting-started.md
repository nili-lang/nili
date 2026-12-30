# Getting started

## Installing

On Linux and macOS:

```
curl -fsSL https://www.nili-lang.org/install.sh | sh
```

On Windows, in PowerShell:

```
irm https://www.nili-lang.org/install.ps1 | iex
```

Nothing else is needed, and the same command updates Nili later. If you would rather do it by hand, get the archive
for your system from the [releases](https://github.com/nili-lang/nili/releases) and put `nili` on your `PATH`.

Check that it works:

```
$ nili --version
nili 0.8.4
```

## Hello

Put this in `hello.nili`:

```nili
func main() {
    print("hello, world");
}
```

```output
hello, world
```

Build it and run it:

```
$ nili build hello.nili -o hello
$ ./hello
hello, world
```

`nili build` checks the program, compiles it and leaves a program you can run. On Windows it is called
`hello.exe`. The program needs nothing else to run, not even Nili.

A program for another system is made with `--target`, from any of them for any of them:

```
$ nili build hello.nili -o hello --target windows
```

The others are `macos`, `linux` and `linux-arm`.

`main` is where the program starts. `print` takes any number of values, writes them separated by spaces and ends
the line:

```nili
func main() {
    print("one", 2, 3.5, true, 'x');
}
```

```output
one 2 3.5 true x
```

## Errors

The compiler tells you where it stopped and, most of the time, how to fix it. Put this in `count.nili`:

```
func main() {
    count = 1;
    count = count + 1;
}
```

```
$ nili build count.nili -o count
count.nili:3:5: error: cannot assign to immutable 'count'
 3 |     count = count + 1;
   |     ^
   = help: declare it as `mut count = ...` to change it
```

The next chapter is about what that means.

## Exit codes

`main` can return an `int`. It becomes the program's exit code, which the shell sees. It has to be between 0 and
255:

```nili
func main() -> int {
    print("something went wrong");
    return 1;
}
```

```output
something went wrong
```

`nili -c file.nili` only checks a program, without building it. That is the fastest way to find errors while you
write.
