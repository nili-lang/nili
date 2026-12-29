# Ownership

This chapter is the one that makes Nili different. It is short, because the idea is short.

## Values that own memory

Some values hold memory on the heap: `String`, `Vec`, `Map` and `Box`, and every struct, enum or array that has
one of them inside. Each such value has exactly one owner, a variable. When the variable's block ends, the memory
is freed. No garbage collector runs and nothing is counted.

Everything else, numbers, `bool`, `char`, `str` and structs made only of those, is copied whenever it goes
somewhere, and you never have to think about it.

## Moving

Giving an owning value to another variable, to a function or back with `return` moves it. The new place owns it,
and the old name can't be used any more:

```
s = String.from("hi");
t = s;
print(s);
```

```
own.nili:4:11: error: use of moved value 's'
 4 |     print(s);
   |           ^
   = help: it was moved away before, give it a new value first or lend it with & where it moved
```

A moved variable comes back to life when it gets a new value. And since the owner frees the value, a function
that takes one can hand it back:

```nili
func shout(s: String) -> String {
    mut loud = s;
    loud.push("!");
    return loud;
}

func main() {
    mut s = String.from("hi");
    s = shout(s);
    print(s);
}
```

```output
hi!
```

## Lending

Moving a value in and out of every function would be tiring. Usually a function only needs to look at a value,
or change it, and then give it back. That is lending, written with `&`:

```nili
func count_a(text: &String) -> int {
    mut n = 0;
    for c in text {
        if c == 'a' {
            n += 1;
        }
    }
    return n;
}

func add_tail(text: &mut String) {
    text.push(" banana");
}

func main() {
    mut s = String.from("banana");
    add_tail(&mut s);
    print(s, count_a(&s));
}
```

```output
banana banana 6
```

`&s` lends `s` to look at, and `&mut s` lends it to change. After the call, `s` is still yours.

## The rule

Here is the whole idea:

**a reference can't outlive what it looks at.**

You can pass `&x` to a function, or keep it in a variable while you work with it:

```nili
struct Player { name: String, hp: int }

func main() {
    mut team = Vec.from([Player { name: String.from("ada"), hp: 5 }, Player { name: String.from("bo"), hp: 9 }]);

    p = &mut team[1];
    p.hp -= 2;
    p.name.push("!");
    print(p.name, p.hp);

    team.pop();
    print(len(team));
}
```

```output
bo! 7
1
```

After `team.pop()` there is nothing left for `p` to look at. Using it below that line doesn't compile:

```
own.nili:12:11: error: 'p' looks into 'team', which was used on line 11
 12 |     print(p.hp);
    |           ^
    = help: use 'p' before that, or make a new reference after it
```

A `mut` variable can look at one thing first and at another later:

```nili
struct Player { name: String, hp: int }

func main() {
    team = Vec.from([Player { name: String.from("ada"), hp: 5 }, Player { name: String.from("bo"), hp: 9 }]);

    mut best = &team[0];
    for p in team {
        if p.hp > best.hp {
            best = p;
        }
    }
    print(best.name);
}
```

```output
bo
```

A function can give back a reference too, or an `Option` of one:

```nili
struct Player { name: String, hp: int }

func find(team: &Vec[Player], name: str) -> Option[&Player] {
    for p in team {
        if p.name == name {
            return Some(p);
        }
    }
    return None;
}

func weakest(team: &mut Vec[Player]) -> &mut Player {
    mut at = 0;
    for i, p in team {
        if p.hp < team[at].hp {
            at = i;
        }
    }
    return &mut team[at];
}

func main() {
    mut team = Vec.from([Player { name: String.from("ada"), hp: 5 }, Player { name: String.from("bo"), hp: 9 }]);

    weakest(&mut team).hp += 10;
    if let Some(p) = find(&team, "ada") {
        print(p.name, p.hp);
    }
}
```

```output
ada 15
```

What comes back looks into what went in, so `team` can't change while it is used. In a method it looks into `self`. A
reference to a local variable can't be given back, that variable is gone when the function ends. With two reference
parameters both are taken, unless the function says which one it is: `func pick(team: &Vec[Player], order: &Vec[int]) ->
&Player from team` leaves `order` free.

A reference can't be put in a struct or a list. So the compiler always sees what it looks into, nothing can point at freed
memory, and there are no lifetimes to write down. Inside one call, a value can be lent to change once, or to look at many
times, but not both at once:

```
both(&mut v, &v);
```

```
own.nili:4:18: error: cannot borrow 'v' as mutable while it is also borrowed
 4 |     both(&mut v, &v);
   |                  ^
   = help: one call can change 'v' or look at it, not both, copy what it reads into a variable first
```

The same goes for something that is still being read while a later part of the line changes it:

```
print(names[0], clear(&mut names));
```

```
own.nili:4:26: error: cannot change 'names' here, something before this still looks into it
 4 |     print(names[0], clear(&mut names));
   |                          ^
   = help: work out the part that changes 'names' first and keep it in a variable
```

## str and String

A `str` is text you can look at. A `String` can be given where a `str` is wanted, and is then lent for the call,
so functions that only read text should take a `str`: they work for both.

```nili
func initial(name: str) -> char {
    for c in name {
        return c;
    }
    return '?';
}

func main() {
    owned = String.from("grace");
    print(initial(owned), initial("ada"));
    print(owned);
}
```

```output
g a
grace
```

## Looping over owned items

`for` over a list of owned values lends each one to the loop variable, the same way `&` lends to a function.
While the loop runs, the list itself can't change, because that could free an item the loop is looking at:

```nili
func main() {
    names = Vec.from([String.from("ada"), String.from("grace")]);
    mut total = 0;
    for name in names {
        total += len(name);
        if name == "grace" {
            print("found", name);
        }
    }
    print(total, len(names));
}
```

```output
found grace
8 2
```

## Taking things out

Only a whole variable can move. To take one item out of a list, a map or a box, use what takes it out, like
`pop`, `remove` or a `match`, so nothing is left behind that someone else thinks it owns:

```nili
func main() {
    mut names = Vec.from([String.from("ada"), String.from("grace")]);
    first = names.remove(0);
    print(first, len(names));
}
```

```output
ada 1
```

## When it stops

The owner frees its value at the end of its block, after any `defer` there has run. That is all the memory
management a Nili program does, and you never write it yourself.

When a value stands for something else than memory, like a connection that has to be closed, `impl Drop` says what
happens as it goes away:

```nili
struct Door { name: str }

impl Drop for Door {
    func drop(mut self) {
        print("closing the", self.name);
    }
}

func main() {
    front = Door { name: "front door" };
    {
        back = Door { name: "back door" };
        print("through the", back.name);
    }
    print("still inside, the", front.name, "is open");
}
```

```output
through the back door
closing the back door
still inside, the front door is open
closing the front door
```

It runs exactly once, also after a `?` or a `return` in the middle, and a value that was moved takes it along.
