# Many things at once

A computer has several cores, and a program that uses only one leaves the rest idle. In most languages threads are
where the hardest mistakes live, because two of them can touch the same value at the same time. In Nili such a program
does not compile.

## Work over the cores

`thread.map` works out one result for each number, spread over the cores, and gives them back in order:

```nili
import std.thread;

func is_prime(n: int) -> bool {
    if n < 2 {
        return false;
    }
    mut d = 2;
    while d * d <= n {
        if n % d == 0 {
            return false;
        }
        d += 1;
    }
    return true;
}

func main() {
    counts = thread.map(10, func(part: int) -> int {
        mut found = 0;
        for n in part * 1000..(part + 1) * 1000 {
            if is_prime(n) {
                found += 1;
            }
        }
        return found;
    });
    print(counts);
    print(counts.fold(0, func(a: int, b: &int) -> int { return a + *b; }));
}
```

```output
[168, 135, 127, 120, 119, 114, 117, 107, 110, 112]
1229
```

The function may read what is around it, since nobody changes that meanwhile. Changing it is an error:

```
race.nili:6:9: error: this changes 'total', but thread.each runs the function on several threads at once
 6 |         total += i;
   |         ^
   = help: give back what each one works out with thread.map instead, and put it together after
```

## async and await

`async` in front of a call starts it on a thread of its own and goes on at once. `await` waits for the result:

```nili
import std.time;

func fetch(name: str, ms: int) -> String {
    time.sleep(ms);
    return f"{name} is here";
}

func main() {
    slow = async fetch("the big one", 60);
    quick = async fetch("the small one", 20);
    print("both are on their way");
    print(await quick);
    print(await slow);
}
```

```output
both are on their way
the small one is here
the big one is here
```

This takes as long as the slower of the two, not as long as both. Any function can be started like this and any function
can wait, there is no special kind for it. What the call gets moves to the thread, so afterwards only the thread has it. A
task that gives a `Result` works with `?`: `await task?`.

`await` also takes a `Vec` of tasks and gives all results in their order.

## Channels

Threads that run for longer send each other values through a channel. What is sent moves, the sender has it no more:

```nili
import std.thread;

func main() {
    let (out, lines): (thread.Sender[String], thread.Receiver[String]) = thread.channel();
    thread.start(out, func(out: thread.Sender[String]) {
        for i in 1..=3 {
            out.send(f"line {i}");
        }
    });
    for line in lines {
        print(line);
    }
    print("nobody sends any more");
}
```

```output
line 1
line 2
line 3
nobody sends any more
```

The loop ends when the last sender is gone.

## A mutex

When several threads really have to change the same value, `thread.mutex` holds it and lets one at a time have it:

```nili
import std.thread;

func main() {
    hits = thread.mutex(0);
    mut workers: Vec[thread.Task[bool]] = Vec.new();
    for _ in 0..4 {
        workers.push(async work(hits.share()));
    }
    await workers;
    print(hits.get());
}

func work(hits: thread.Mutex[int]) {
    for _ in 0..1000 {
        hits.change(func(n: &mut int) { *n += 1; });
    }
}
```

```output
4000
```

There is no way to forget the lock, since the value can only be reached through it.
