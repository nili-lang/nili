# Close to the machine

Everything so far is checked by the compiler, so it can't crash or read memory it should not. This chapter is
about the parts it can't check: calling C, raw pointers, assembly and programs with no operating system under
them. They are for drivers, kernels and libraries written in C.

## ikwid

Code the compiler can't check has to sit inside `ikwid { ... }` or an `ikwid func`. The word stands for "I know
what I'm doing", and it marks exactly the lines to look at when something goes wrong. A program without `ikwid`
can't break memory safety.

## Calling C

`extern func` names a C function. Its parameters and result are numbers, `bool`, `char`, raw pointers and structs
of them, and a `str` is passed as a nul ended copy:

```nili
extern func strlen(s: str) -> u64;

func c_length(s: str) -> int {
    ikwid {
        return int(strlen(s));
    }
}

func main() {
    print(c_length("hello"));
}
```

```output
5
```

Libraries are linked with `-l`, like `nili build app.nili -o app -lm`. An `extern func` with a body goes the
other way: it is a Nili function that C calls, by its name or as a callback:

```nili
struct Divided { whole: i32, rest: i32 }

extern func div(a: i32, b: i32) -> Divided;
extern func qsort(items: *u8, count: uint, size: uint, compare: extern func(*u8, *u8) -> i32);

extern func smaller_first(a: *u8, b: *u8) -> i32 {
    left: *i32 = ptr_from(uint(a));
    right: *i32 = ptr_from(uint(b));
    ikwid {
        return left.read() - right.read();
    }
}

func main() {
    mut items: [i32; 4] = [30, 10, 40, 20];
    ikwid {
        print(div(17, 5));
        qsort(ptr_from(uint(ptr_to(items[0]))), 4, 4, smaller_first);
    }
    print(items);
}
```

```output
Divided { whole: 3, rest: 2 }
[10, 20, 30, 40]
```

`nili build seal.nili -o libseal.so --lib` makes a library of those functions and a `.h` next to it. C, C++, Python and
anything else that can load a library can then call them, and the program they are in needs no `main`.

Nobody has to write that down for a whole library. `nili bind` reads its headers and makes a module of them:

```
nili bind sqlite3.h
nili build app.nili -o app -lsqlite3
```

The first line writes `sqlite3.nili`, and `import sqlite3;` brings in every function, struct and constant of SQLite. It uses
`clang` to read C, which only has to be there for that one step.

## Raw pointers

A `*T` is an address. Nili does not know what lives there, so reading and writing through it need `ikwid`.
`offset(n)` moves `n` items forward and is only arithmetic:

```nili
func main() {
    v = Vec.from([10, 20, 30]);
    ikwid {
        p = v.as_ptr();
        print(p.read(), p.offset(2).read());
        print(uint(p.offset(1)) - uint(p), "bytes per item");
    }
}
```

```output
10 30
8 bytes per item
```

Every `read` and `write` happens exactly where it is written and is never merged or dropped, which is what
device registers need. `ptr_from(address)` makes a pointer from a number:

```
ikwid func clear_screen() {
    screen: *u16 = ptr_from(0xb8000);
    for i in 0..80 * 25 {
        screen.offset(i).write(0x0720);
    }
}
```

`copy_from` moves many items at once, also when the two places overlap, and `slice_from` looks at what is at an address
as a slice, so a loop or a function of yours can go over it:

```nili
WIDTH = 4;
HEIGHT = 3;
mut screen: [u16; WIDTH * HEIGHT] = [7; WIDTH * HEIGHT];

func main() {
    screen[..WIDTH] = [1; WIDTH];
    ikwid {
        top = ptr_to(screen[0]);
        top.offset(WIDTH).copy_from(top, WIDTH);
        for cell in slice_from(top.offset(WIDTH - 1), 3) {
            print(cell);
        }
    }
    print(screen);
}
```

```output
1
1
1
[1, 1, 1, 1, 1, 1, 1, 1, 7, 7, 7, 7]
```

The length of an array can be a global that never changes, or a sum of those. `screen[..WIDTH] = ...` copies over a part
of an array without any `ikwid`, because both lengths are checked.

## One step for every core

When two cores add to the same number at the same time, one of them can get lost. The atomic methods of a pointer change
a number in one step:

```nili
mut lock: u32 = 0;
mut ticks: u64 = 0;

ikwid func tick() {
    while !ptr_to(lock).atomic_cas(0, 1) { }
    ticks += 1;
    ptr_to(lock).atomic_store(0);
}

func main() {
    ikwid {
        tick();
        print(ptr_to(ticks).atomic_add(5), ticks);
    }
}
```

```output
1 6
```

`atomic_cas(0, 1)` writes a 1 only when a 0 is there and says whether it did, which is all a spin lock needs. The others
are `atomic_load`, `atomic_swap`, `atomic_sub`, `atomic_and`, `atomic_or` and `atomic_xor`.

## Bits

Free pages in a bitmap, a hash or a number from the network need more than `&` and `|`. Every integer has these:

```nili
func main() {
    free: u8 = 0b01101000;
    print(free.count_ones(), free.trailing_zeros(), free.leading_zeros());
    print(free.rotate_left(1));
    port: u16 = 0x5000;
    print(port.swap_bytes());
}
```

```output
3 3 1
208
80
```

## Layouts the hardware wants

The compiler puts the fields of a struct in the order that takes the least room. A struct that a raw pointer like
`*Entry` reaches anywhere in the program keeps the order you wrote, laid out like C does it.

Some structures must look exactly like the hardware says. A `packed` struct has no gaps between its fields, and
`align(n)` puts a variable on an address that is a multiple of `n`. `size_of` and `align_of` tell you what the
compiler made:

```nili
struct Normal { a: u8, b: u32 }
struct Gdtr packed { limit: u16, base: u64 }

mut table: [u64; 512] align(4096) = [0; 512];

func main() {
    print(size_of(Normal), size_of(Gdtr), align_of(u64));
    table[0] = 1;
}
```

```output
8 10 8
```

## Assembly

`asm` puts machine instructions right into a function. The first string is the code, the second says where the
values go, in LLVM's form:

```
ikwid func outb(port: u16, value: u8) {
    asm("outb $1, $0", "{dx},{al}", port, value);
}

ikwid func read_cr3() -> u64 {
    cr3: u64 = asm("movq %cr3, $0", "=r");
    return cr3;
}
```

These are x86_64 instructions, so this example only builds there. A mistake in the assembly is an error at the
line of the `asm`, like any other.

Some code cannot live inside a function at all, like the first instructions an interrupt runs. An `ikwid { }`
block at the top of a file with only `asm("...")` calls in it is assembly for the whole program. What it defines
is reached by name: functions through `extern func`, data through `extern mut` with a type and no value.

```
ikwid {
    asm(".globl add_two");
    asm("add_two:\n lea 2(%rdi), %rax\n ret");
    asm(".data\n.globl primes\nprimes: .quad 2, 3, 5, 7\n.text");
}

extern func add_two(x: int) -> int;
extern mut primes: [u64; 4];

func main() {
    ikwid {
        print(add_two(40), primes[3]);
    }
}
```

This prints `42 7`, on x86_64 only, like the example before it. `extern mut` with a value goes the other way. It puts a global under its own C name, for a boot loader or C code
that reads and writes it, and the optimizer never assumes it still holds what it was given.

## Text without a heap

A `str` is an address and a length, and what it shows can't be changed. Text you build yourself goes into an array of
bytes, and `str_from` looks at those bytes as a `str` without copying them:

```nili
mut line: [u8; 32] = "tick 0";

func main() {
    line[5] = 55;
    ikwid {
        print(str_from(ptr_to(line[0]), 6));
    }
}
```

```output
tick 7
```

It needs no `malloc`, so it works in a kernel from the first instruction. Nili can't check that the bytes are UTF-8 or
that they stay there, so that is up to you.

## A kernel

`--freestanding` builds an object with no C library under it, for a kernel or firmware to link:

```
nili build kernel.nili -o kernel.o --freestanding --target x86_64
```

The kernel says what to do on a panic, since there is nobody to print to, and exports the function the boot code
calls:

```
ikwid func panic(message: str) {
    while true { }
}

extern func kmain() -> u32 {
    mut lines: Vec[int] = Vec.new();
    lines.push(1);
    return u32(len(lines));
}
```

`String`, `Vec`, `Map` and the rest still work, from a small runtime written in Nili that goes into the object.
The kernel gives it `memcpy`, `memset`, `memmove`, `memcmp` and, when the heap is used, `malloc`, `realloc` and
`free`. `print`, files and the command line need an operating system, and using them is an error at the line
that does. [language.md](../language.md#freestanding-builds) lists every detail, and
[tests/freestanding](../../tests/freestanding) has kernels that the tests build and run.
