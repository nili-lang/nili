# Text, lists and maps

## String

A `String` is text that grows. It starts from nothing or from a `str`:

```nili
func main() {
    mut s = String.new();
    s.push("hello");
    s.push_char(',');
    s.push(" world");
    print(s, len(s));
    print(s.contains("world"), s.slice(0, 5));
    print(s == "hello, world");
}
```

```output
hello, world 12
true hello
true
```

`len` counts bytes, and text is UTF-8, so `é` counts as two. `for c in s` walks the characters, and
`to_string` turns any basic value into a `String`:

```nili
func main() {
    mut line = String.from("café ");
    line.push(to_string(42));
    print(len(line));
    for c in line {
        if c == 'é' {
            print("found it");
        }
    }
}
```

```output
8
found it
```

To build text out of values, an `f` before the quote puts any value between braces into it. `split` and
`words` take text apart again:

```nili
func main() {
    name = "ada";
    year = 1815;
    line = f"{name} was born in {year}, {2026 - year} years ago";
    print(line);
    parts = line.words();
    print(len(parts), parts[0], "a,b,,c".split(",")[3]);
}
```

```output
ada was born in 1815, 211 years ago
8 ada c
```

## Arrays

An array has a fixed number of items, written in its type: `[int; 3]`. A slice `a[i..j]` looks at part of it,
and has the type `[]int`. Like a reference it is only lent: pass it to a function, loop over it or keep it in a
variable while the array stays as it is:

```nili
func sum(items: []int) -> int {
    mut total = 0;
    for x in items {
        total += x;
    }
    return total;
}

func main() {
    numbers = [4, 8, 15, 16, 23, 42];
    print(len(numbers), numbers[0], sum(numbers[1..3]), sum(numbers[..]));
}
```

```output
6 4 23 108
```

An index outside the array stops the program, it never reads memory that is not there.

A function for arrays of any length takes the length as a type parameter, written `N: int`. Structs can have one too,
and then the length is part of the type:

```nili
struct Last[N: int] {
    items: [int; N],
    at: int,
}

impl Last[N] {
    func new() -> Last[N] {
        return Last { items: [0; N], at: 0 };
    }

    func add(mut self, x: int) {
        self.items[self.at % N] = x;
        self.at += 1;
    }
}

func total[N: int](items: [int; N]) -> int {
    mut sum = 0;
    for x in items {
        sum += x;
    }
    return sum;
}

func main() {
    mut last: Last[3] = Last.new();
    for i in 1..=5 {
        last.add(i * 10);
    }
    print(last.items, total(last.items));
}
```

```output
[40, 50, 30] 120
```

## Vec

A `Vec` is a list that grows:

```nili
func main() {
    mut v: Vec[int] = Vec.new();
    for i in 0..5 {
        v.push(i * i);
    }
    v.insert(0, 100);
    print(len(v), v[0], v[5], v.contains(9));
    v.remove(0);
    print(v[0]);
}
```

```output
6 100 16 true
0
```

`Vec.new()` takes its item type from where it goes, here the `Vec[int]` written on the variable.
`Vec.from([...])` makes one from an array. Where a list is expected anyway the array is enough, `v: Vec[int] = [1, 2, 3];`.

A list has methods that take a function, for picking and changing what is in it:

```nili
func main() {
    mut words = Vec.from(["seal", "ice", "water", "fin"]);
    words.sort();
    print(words);
    print(words.filter(func(w: &str) -> bool { return len(*w) > 3; }));
    print(words.map(func(w: &str) -> int { return len(*w); }));
}
```

```output
["fin", "ice", "seal", "water"]
["seal", "water"]
[3, 3, 4, 5]
```

Some look at a list in pieces, or put it together with another one:

```nili
func main() {
    names = Vec.from(["seal", "whale", "orca"]);
    sizes = Vec.from([2, 25, 8]);
    print(sizes.max(), names.first(), names.get(9));
    print(names.zip(&sizes));
    print(sizes.chunks(2), sizes.windows(2));
    print(names.group_by(func(n: &str) -> int { return len(*n); })[4]);
}
```

```output
Some(25) seal None
[("seal", 2), ("whale", 25), ("orca", 8)]
[[2, 25], [8]] [[2, 25], [25, 8]]
["seal", "orca"]
```

`any`, `all`, `find`, `fold` and more are there too. [language.md](../language.md#builtins) lists all of them.

## Map

A `Map` finds a value by its key. Keys are numbers, `char`, `bool` or text:

```nili
func main() {
    mut ages: Map[String, int] = Map.new();
    ages.insert(String.from("ada"), 36);
    ages.insert(String.from("grace"), 85);
    ages.insert(String.from("ada"), 37);
    print(len(ages), ages["ada"], ages.contains("linus"));
}
```

```output
2 37 false
```

`m[key]` stops the program when the key is missing. When it may be missing, `get` gives an `Option`, which is
the next chapter. A map does not keep any order, so `keys()` can come out in any order.

`for` goes over a map with a name for the key and one for the value. Over a list the first name is the index. With `mut`
the loop changes what it goes over:

```nili
func main() {
    mut words = Vec.from([String.from("sea"), String.from("ice")]);
    for i, w in words {
        print(i, w);
    }
    for mut w in words {
        w.push("!");
    }
    print(words);

    mut ages: Map[str, int] = Map.new();
    ages.insert("ada", 36);
    for name, mut age in ages {
        age += len(name);
    }
    for name, age in ages {
        print(name, age);
    }
}
```

```output
0 sea
1 ice
["sea!", "ice!"]
ada 39
```

A pattern in place of the name takes each item apart:

```nili
func main() {
    ages = [("ada", 36), ("linus", 21)];
    for (name, age) in ages {
        print(f"{name} is {age}");
    }
    for i, (name, _) in ages {
        print(i, name);
    }
}
```

```output
ada is 36
linus is 21
0 ada
1 linus
```

When only the keys matter, `std.set` has a `Set`:

```nili
import std.set;

func main() {
    mut seen = set.from(Vec.from([3, 1, 3]));
    print(seen.insert(1), seen.insert(7), seen.len());
    print(seen.contains(&3), seen.contains(&4));
}
```

```output
false true 3
true false
```

Three more modules hold things in an order. `std.deque` has a list that is quick at both ends, `std.heap` one that always
gives the smallest item next, and `std.sorted_map` a map with its keys sorted:

```nili
import std.deque;
import std.heap;
import std.sorted_map;

func main() {
    mut line = deque.from(Vec.from(["ada", "grace"]));
    line.push_back("linus");
    print(line.pop_front(), line.len());

    mut jobs = heap.from(Vec.from([30, 5, 12]));
    jobs.push(1);
    print(jobs.pop(), jobs.pop());

    mut depths: sorted_map.SortedMap[str, int] = sorted_map.new();
    depths.insert("seal", 600);
    depths.insert("orca", 1000);
    print(depths.items(), depths.first());
}
```

```output
Some("ada") 2
Some(1) Some(5)
[("orca", 1000), ("seal", 600)] Some(("orca", 1000))
```

## Things that point at each other

A struct can't hold a reference, so when items need to know each other, they live in a `std.pool` and keep keys:

```nili
import std.pool;

struct Fish { name: String, friend: Option[pool.Key] }

func main() {
    mut sea: pool.Pool[Fish] = pool.new();
    ada = sea.add(Fish { name: String.from("ada"), friend: None });
    bo = sea.add(Fish { name: String.from("bo"), friend: Some(ada) });

    if let Some(fish) = sea.get_mut(ada) {
        fish.name.push(" the seal");
    }
    if let Some(fish) = sea.get(sea.get(bo).unwrap().friend.unwrap()) {
        print(fish.name);
    }

    sea.remove(ada);
    sea.add(Fish { name: String.from("cy"), friend: None });
    print(sea.contains(ada), sea.len());
}
```

```output
ada the seal
false 2
```

`cy` may sit where `ada` was, but the old key doesn't open the new item. It just finds nothing.

## Counting words

Everything from this chapter together. `order` remembers the words in the order they first came, since the map
does not:

```nili
func count(counts: &mut Map[String, int], order: &mut Vec[String], word: str) {
    if len(word) == 0 {
        return;
    }
    if counts.contains(word) {
        counts[word] += 1;
    } else {
        counts.insert(String.from(word), 1);
        order.push(String.from(word));
    }
}

func main() {
    text = "the cat and the hat and the bat";
    mut counts: Map[String, int] = Map.new();
    mut order: Vec[String] = Vec.new();
    mut word = String.new();
    for c in text {
        if c == ' ' {
            count(&mut counts, &mut order, word);
            word = String.new();
        } else {
            word.push_char(c);
        }
    }
    count(&mut counts, &mut order, word);

    print(len(order), "different words");
    for i in 0..len(order) {
        print(order[i], counts[order[i]]);
    }
}
```

```output
5 different words
the 3
cat 1
and 2
hat 1
bat 1
```
