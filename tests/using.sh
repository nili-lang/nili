#!/bin/sh
# Verify cleanup order, ownership, and real file output before the process exits.
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/files.nili" <<'EOF'
import std.c;

pub struct File { private raw: *u8, private label: String }
impl File {
    func write(&self, text: str) {
        ikwid {
            if c.fwrite(text.as_ptr(), 1, uint(len(text)), self.raw) != uint(len(text)) {
                panic("write failed");
            }
        }
    }
    func close(self) {
        ikwid {
            if c.fclose(self.raw) != 0 {
                panic("close failed");
            }
        }
        print("closed", self.label);
    }
}

pub ikwid func open(dir: str, label: str) -> Result[File, str] {
    raw = c.nili_create_private(f"{dir}/{label}");
    if is_null(raw) { return Err("open failed"); }
    return Ok(File { raw: raw, label: String.from(label) });
}

pub func consume(f: File) { f.close(); }
EOF

cat > "$tmp/main.nili" <<'EOF'
import files;

func contents(dir: str, name: str) -> String {
    return read_file(f"{dir}/{name}").unwrap();
}

func normal(dir: str) {
    f = "outer";
    using f: files.File = files.open(dir, "normal").unwrap() {
        f.write("a");
        defer f.write("b");
        defer print("body defer");
    }
    print(f, contents(dir, "normal"));
}

func early(dir: str) -> int {
    using f = files.open(dir, "return").unwrap() {
        f.write("return text");
        return 7;
    }
}

func fail() -> Result[int, str] { return Err("stop"); }

func propagation(dir: str, name: str) -> Result[int, str] {
    using f = files.open(dir, name)? {
        f.write("before error");
        fail()?;
    }
    return Ok(0);
}

func loops(dir: str) {
    for i in 0..3 {
        using f = files.open(dir, f"loop-{i}").unwrap() {
            f.write("loop text");
            if i == 0 { continue; }
            break;
        }
    }
    print(contents(dir, "loop-0"), contents(dir, "loop-1"));
}

func nested(dir: str) {
    using f = files.open(dir, "outside").unwrap() {
        using inner = files.open(dir, "inside").unwrap() {
            inner.write("inside text");
        }
        f.write(contents(dir, "inside"));
    }
    print(contents(dir, "outside"));
}

struct Badge[T] { label: String, payload: T }
impl Badge[T] {
    func close(self) { print("generic close", self.label); }
}

func generic[T](payload: T) {
    using b = (Badge { label: String.from("badge"), payload: payload }) {
        print(b.payload);
    }
}

func reversible(abort: bool) -> Result[int, str] {
    mut count = 1;
    defer print("undo outer", count);
    undo {
        using b = (Badge { label: String.from("undo"), payload: 2 }) {
            count = b.payload;
            defer print("undo body", count);
            if abort { fail()?; }
        }
        count = 3;
    }
    return Ok(count);
}

func show_owned(text: String) { print(text); }

func call(f: &func()) { f(); }

struct Parts { current: String, retained: String }

func nested_parts() {
    mut p = Parts { current: String.from("first"), retained: String.from("keep") };
    for i in 0..2 {
        if i == 0 {
            show_owned(p.current);
            p.current = String.from("next");
            using b = (Badge { label: String.from("loop"), payload: 0 }) {
                defer call(func() { print("part defer", p.current, p.retained, b.payload); });
                continue;
            }
        }
        print("kept", p.retained);
    }
    print("after loop", p.current);
}

func scoped_defer(branch: bool) {
    text = String.from("scope");
    if branch {
        defer print("branch", text);
    } else {
        defer defer call(func() { print("nested closure", text); });
    }
    { defer print("second block", text); }
    show_owned(text);
}

func deferred(dir: str) {
    defer {
        text = String.from("defer local");
        show_owned(text);
        using f = files.open(dir, "deferred").unwrap() { f.write("deferred text"); }
    }
    defer defer print("nested defer");
}

func main() {
    dir = arg(1);
    normal(dir);
    print(early(dir), contents(dir, "return"));
    print(propagation(dir, "try"), contents(dir, "try"));
    print(propagation(dir, "normal"));
    loops(dir);
    nested(dir);
    generic(9);
    generic(String.from("owned"));
    deferred(dir);
    print(contents(dir, "deferred"));
    scoped_defer(true);
    scoped_defer(false);
    print(reversible(true));
    print(reversible(false));
    nested_parts();
    using = 17;
    print(using);
}
EOF

cat > "$tmp/want" <<'EOF'
body defer
closed normal
outer ab
closed return
7 return text
closed try
Err("stop") before error
Err("open failed")
closed loop-0
closed loop-1
loop text loop text
closed inside
closed outside
inside text
9
generic close badge
owned
generic close badge
nested defer
defer local
closed deferred
deferred text
branch scope
second block scope
scope
nested closure scope
second block scope
scope
undo body 2
generic close undo
undo outer 1
Err("stop")
undo body 2
generic close undo
undo outer 3
Ok(3)
first
part defer next keep 0
generic close loop
kept keep
after loop next
17
EOF

mkdir "$tmp/data"
"$nili" -p "$tmp/main.nili" > "$tmp/ast"
grep -Fq 'using f: files.File' "$tmp/ast"
"$nili" run "$tmp/main.nili" "$tmp/data" > "$tmp/actual"
diff -u "$tmp/want" "$tmp/actual"

expect_using_error() {
    printf 'import files;\n%s\nfunc main() {\n%s\n}\n' "${4:-}" "$3" > "$tmp/$1.nili"
    status=0
    NO_COLOR=1 "$nili" check "$tmp/$1.nili" > "$tmp/actual" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "error: $2" "$tmp/actual"; then
        printf 'FAIL %s: expected %s (exit 1), got exit %s\n' "$1" "$2" "$status" >&2
        cat "$tmp/actual" >&2
        return 1
    fi
}

expect_using_error moved "cannot move 'f', a defer still uses it" 'using f = files.open(".", "unused").unwrap() { files.consume(f); }'
expect_using_error called "cannot move 'f', a defer still uses it" 'using f = files.open(".", "unused").unwrap() { f.close(); }'
expect_using_error immutable "cannot assign to immutable 'f'" 'using f = files.open(".", "unused").unwrap() { f = files.open(".", "another").unwrap(); }'
expect_using_error leaked "undefined name 'f'" 'using f = files.open(".", "unused").unwrap() {} f.write("outside");'
expect_using_error copy 'using needs an owned struct or enum' 'using n = 1 { print(n); }'
expect_using_error absent 'using needs func close(self)' 'using f = (Handle { text: String.new() }) {}' 'struct Handle { text: String }'
expect_using_error borrowed 'using needs func close(self)' 'using f = (Handle { text: String.new() }) {}' 'struct Handle { text: String } impl Handle { func close(&self) {} }'
expect_using_error parameters 'using needs func close(self)' 'using f = (Handle { text: String.new() }) {}' 'struct Handle { text: String } impl Handle { func close(self, mode: int) { print(mode); } }'
expect_using_error result 'using needs func close(self)' 'using f = (Handle { text: String.new() }) {}' 'struct Handle { text: String } impl Handle { func close(self) -> int { return 1; } }'
expect_using_error defer_scope "undefined name 'later'" 'defer later = String.from("not in scope"); print(later);'
expect_using_error defer_move "use of moved value 's'" 'mut s = String.from("before"); moved = s; print(moved); defer s = String.from("too late"); print(s);'
expect_using_error defer_pending "cannot move 's', a defer still uses it" 's = String.from("pending"); defer print(s); { defer print(s); } take(s);' 'func take(s: String) { print(s); }'
expect_using_error nested_defer_pending "cannot move 's', a defer still uses it" 's = String.from("pending"); defer { { defer print(s); } } take(s);' 'func take(s: String) { print(s); }'
expect_using_error partial_defer_capture "cannot move 'r', a defer still uses it" 'r = Record { text: String.from("pending") }; defer invoke(func() { print(r.text); }); take(r.text);' 'struct Record { text: String } func take(s: String) { print(s); } func invoke(f: &func()) { f(); }'

cat > "$tmp/panic.nili" <<'EOF'
import files;
func main() {
    using f = files.open(arg(1), "panic").unwrap() {
        f.write("panic text");
        panic("stop now");
    }
}
EOF
status=0
"$nili" run "$tmp/panic.nili" "$tmp/data" > "$tmp/actual" 2> "$tmp/panic.err" || status=$?
if [ "$status" -ne 101 ] || [ -s "$tmp/actual" ] || ! grep -Fq 'stop now' "$tmp/panic.err"; then
    printf 'FAIL panic: expected exit 101 without running cleanup, got exit %s\n' "$status" >&2
    cat "$tmp/actual" "$tmp/panic.err" >&2
    exit 1
fi
printf 'using and defer resource tests passed\n'
