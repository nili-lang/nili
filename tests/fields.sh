#!/bin/sh
# Exercises field visibility across real imports, including generics and generated display.
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/records.nili" <<'EOF'
pub struct Counter { private value: int, label: String }
impl Counter {
    func new(label: str) -> Counter {
        return Counter { value: 0, label: String.from(label) };
    }
    func step(mut self) -> int {
        self.value += 1;
        return self.value;
    }
}

pub struct Cell[T] { private item: T }
pub type IntCell = Cell[int];
pub func cell[T](item: T) -> Cell[T] {
    return Cell { item: item };
}
pub func take[T](c: Cell[T]) -> T {
    return c.item;
}

pub struct Task { private call: func(int) -> int }
func twice(n: int) -> int { return n * 2; }
pub func task() -> Task { return Task { call: twice }; }
pub func result(t: &Task) -> int { return t.call(3); }

pub struct PublicTask { call: func(int) -> int }
pub func public_task() -> PublicTask { return PublicTask { call: twice }; }

pub struct Custom[T] { private item: T }
impl Show for Custom[T] {
    func show(&self) -> String { return f"custom {self.item}"; }
}
pub func custom[T](item: T) -> Custom[T] {
    return Custom { item: item };
}

pub struct Open { private: int }
pub func read(n: &int) -> int { return *n; }
EOF

cat > "$tmp/main.nili" <<'EOF'
import records;

func main() {
    mut c = records.Counter.new("jobs");
    print(c.step(), c.step());
    c.label = String.from("queue");
    print(c.label, c);
    cell = records.cell(String.from("owned"));
    print(cell);
    print(records.take(cell));
    t = records.task();
    print(records.result(&t));
    print(t, f"{t}");
    print(records.cell(records.result));
    print(records.custom(5));
    v = records.Open { private: 7 };
    print(v.private);
}
EOF
cat > "$tmp/want" <<'EOF'
1 2
queue records.Counter { label: "queue" }
records.Cell {}
owned
6
records.Task {} records.Task {}
records.Cell {}
custom 5
7
EOF

"$nili" fmt "$tmp/records.nili"
"$nili" fmt --check "$tmp/records.nili"
"$nili" -p "$tmp/records.nili" > "$tmp/ast"
grep -Fq 'private value: int' "$tmp/ast"
grep -Fq 'private: int' "$tmp/ast"
"$nili" run "$tmp/main.nili" > "$tmp/actual"
diff -u "$tmp/want" "$tmp/actual"

expect_field_error() {
    printf 'import records;\nfunc main() {\n%s\n}\n' "$3" > "$tmp/$1.nili"
    status=0
    NO_COLOR=1 "$nili" check "$tmp/$1.nili" > "$tmp/actual" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "error: $2" "$tmp/actual"; then
        printf 'FAIL %s: expected %s (exit 1), got exit %s\n' "$1" "$2" "$status" >&2
        cat "$tmp/actual" >&2
        return 1
    fi
}

expect_field_error read "field 'value' is private" 'c = records.Counter.new("x"); print(c.value);'
expect_field_error write "field 'value' is private" 'mut c = records.Counter.new("x"); c.value = 1;'
expect_field_error compound_write "field 'value' is private" 'mut c = records.Counter.new("x"); c.value += 1;'
expect_field_error boxed "field 'value' is private" 'b = box(records.Counter.new("x")); print(b.value);'
expect_field_error borrowed "field 'value' is private" 'c = records.Counter.new("x"); print(records.read(&c.value));'
expect_field_error call "field 'call' is private" 't = records.task(); print(t.call(1));'
expect_field_error visible_callback 'cannot print records.PublicTask' 'print(records.public_task());'
expect_field_error generic_read "field 'item' is private" 'c = records.cell(1); print(c.item);'
expect_field_error literal 'cannot construct Counter outside its module' 'print(records.Counter { value: 1, label: String.new() });'
expect_field_error generic_literal 'cannot construct Cell outside its module' 'print(records.Cell { item: 1 });'
expect_field_error expected_literal 'cannot construct Cell outside its module' 'c: records.Cell[int] = records.Cell { item: 1 }; print(c);'
expect_field_error alias_literal 'cannot construct IntCell outside its module' 'print(records.IntCell { item: 1 });'
printf 'field privacy tests passed\n'
