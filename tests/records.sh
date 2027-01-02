#!/bin/sh
# a big program keeps a record of each function, so one whose body did not change is not checked again. here one body
# changes and others, which did not, have to be seen in a new light. what a build with records says and makes has to be what
# one without them does.
# usage: tests/records.sh build/nili
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 1
mkdir warm cold
failed=0
fail() {
    echo "FAIL records: $1"
    failed=1
}

# enough of a program for records
awk 'BEGIN { for (i = 0; i < 1900; i++) printf "pub func pad%d(x: int) -> int {\n    mut sum = x;\n    for i in 0..%d { sum += i * x %% 7; }\n    return sum;\n}\n", i, i % 9 }' > pad.nili

nili() {
    where=$1
    shift
    XDG_CACHE_HOME=$tmp/$where LOCALAPPDATA=$tmp/$where "$nili" "$@" 2>&1
}

# says NAME WORDS: the program in main.nili with records and without, both have to say WORDS
says() {
    rm -rf cold
    mkdir cold
    nili warm check main.nili > a
    nili cold check main.nili > b
    cmp -s a b || fail "$1: check says $(cat a) instead of $(cat b)"
    rm -f out1 out2
    nili warm build main.nili -o out1 -O0 | grep -v '^built' > a
    nili cold build main.nili -o out2 -O0 | grep -v '^built' > b
    [ ! -f out1 ] || ./out1 >> a 2>&1
    [ ! -f out2 ] || ./out2 >> b 2>&1
    cmp -s a b || fail "$1: $(cat a) instead of $(cat b)"
    grep -q "$2" a || fail "$1: $(cat a) does not say $2"
    if [ -f out1 ] && [ "$(uname -s)" = Linux ] && ! cmp -s out1 out2; then
        fail "$1: not the same program"
    fi
}

# main.nili from what is read here, with one word changed after a first build of it as it is
change() {
    { echo 'import pad;'; cat; } > main.nili
    says "$1 before" "$2"
    sed "s/$3/$4/" main.nili > next
    cmp -s next main.nili && fail "$1 changes nothing"
    mv next main.nili
    says "$1" "$5"
}

change kept "3 2" "return len(s);" "names.push(s); return len(s);" "is kept by the function" <<'E2'
mut names: Vec[str] = Vec.new();
func inner(s: str) -> int {
    return len(s);
}
func outer(s: str) -> int {
    return inner(s);
}
func user() -> int {
    text = String.from("abc");
    return outer(text);
}
func main() {
    print(user(), pad.pad1(2));
}
E2

change thread "3" "return x;" "total += x; return x;" "total" <<'E2'
import std.thread;
mut total = 0;
func inner(x: int) -> int {
    return x;
}
func outer(x: int) -> int {
    return inner(x);
}
func main() {
    out = thread.map(4, func(i: int) -> int { return outer(i); });
    print(out[3], total);
}
E2

change lent "1" "return 1;" "names.clear(); return 1;" "names" <<'E2'
mut names: Vec[String] = Vec.new();
func inner() -> int {
    return 1;
}
func outer() -> int {
    return inner();
}
func main() {
    names.push(String.from("a"));
    for name in names {
        print(outer(), name);
    }
}
E2

change undo "5 5" "a += 1;" "a += 1; b += 1;" "5 5" <<'E2'
mut a = 5;
mut b = 5;
func inner() {
    a += 1;
}
func outer() {
    inner();
}
func fails() -> Result[int, String] {
    undo {
        outer();
        return Err(String.from("no"));
    }
}
func main() {
    if fails().is_err() { print(a, b); }
}
E2

change value "3" "return x + 1;" "total += 1; return x + 1;" "total" <<'E2'
import std.thread;
mut total = 0;
func plus(x: int) -> int {
    return x + 1;
}
func use(f: func(int) -> int, x: int) -> int {
    return f(x);
}
func outer(x: int) -> int {
    return use(plus, x);
}
func main() {
    print(thread.map(3, func(i: int) -> int { return outer(i); })[2], total);
}
E2

# who calls a func value from a struct may call any that is used as one, also in a body that did not change
change held "3" "return x + 1;" "total += 1; return x + 1;" "total" <<'E2'
import std.thread;
mut total = 0;
struct Holder { f: func(int) -> int }
func plus(x: int) -> int {
    return x + 1;
}
func pick() -> Holder {
    return Holder { f: plus };
}
func outer(h: &Holder, x: int) -> int {
    f = h.f;
    return f(x);
}
func main() {
    h = pick();
    print(thread.map(3, func(i: int) -> int { return outer(&h, i); })[2], total);
}
E2

# the one that changes the global did not change, only who calls it
change job "3 6" "0..4 { bump(i); }" "0..1 { thread.each(4, bump); }" "total" <<'E2'
import std.thread;
mut total = 0;
func add(x: int) {
    total += x;
}
func bump(x: int) {
    add(x);
}
func main() {
    for i in 0..4 { bump(i); }
    print(3, total);
}
E2

# the body that fails did not change, the lines above it did
change panic "main.nili:4:" "_unused = 1;" "_unused = 1;\\n\\n\\n" "main.nili:7:" <<'E2'
func above() -> int { _unused = 1; return 2; }
func at(v: &Vec[int], i: int) -> int {
    return v[i];
}
func main() {
    print(at(&Vec.from([1]), above()));
}
E2

# nor did the one that uses a default value written further down, it is where the call is
change default "main.nili:4:" "_gap = 1;" "_gap = 1;\\n\\n" "main.nili:4:" <<'E2'
mut zero = 0;
func user() -> int {
    return later();
}
func gone() {
    _gap = 1;
}
func later(x: int = 1 / zero) -> int {
    return x;
}
func main() {
    gone();
    print(user());
}
E2

change macro "6" "x \* 2" "x * 3" "9" <<'E2'
macro times(x) { x * 2 }
func user() -> int {
    return times!(3);
}
func main() {
    print(user());
}
E2

# the macro is in another file, so nothing in this one says that its body has to be read again
echo 'pub macro times(x) { x * 2 }' > lib.nili
{ echo 'import pad;'; echo 'import lib;'; echo 'func user() -> int {'; echo '    return lib.times!(3);'; echo '}'; echo 'func main() { print(user(), pad.pad1(1)); }'; } > main.nili
says "other macro before" "^6 "
echo 'pub macro times(x) { x * 3 }' > lib.nili
says "other macro" "^9 "

change type "Point { x: 1, y: 2 }" "y: int }" "y: u8 }" "Point { x: 1, y: 2 }" <<'E2'
struct Point { x: int, y: int }
func made() -> Vec[Option[Point]] {
    return Vec.from([Some(Point { x: 1, y: 2 })]);
}
func main() {
    print(made());
}
E2

change show "one" "\"one\"" "\"two\"" "two" <<'E2'
struct Point { x: int }
impl Show for Point {
    func show(&self) -> String { return String.from("one"); }
}
func made() {
    print([Point { x: 1 }]);
}
func main() {
    made();
}
E2

change nested "1" "x = 1;" "func inside() { } x = 1;" "top level" <<'E2'
func main() {
    x = 1;
    print(x);
}
E2

# a warning is there in every build, not only in the first
{ echo 'import pad;'; echo 'func odd() {'; echo '    left = 1;'; echo '}'; echo 'func main() { odd(); print(pad.pad1(1)); }'; } > main.nili
says warning "unused variable 'left'"
echo '// more' >> main.nili
says "warning again" "unused variable 'left'"

# the text of a file is not in the body that asks for it
printf one > said.txt
{ echo 'import pad;'; echo 'func said() -> str {'; echo '    return include_str("said.txt");'; echo '}'; echo 'func main() { print(said(), pad.pad1(1)); }'; } > main.nili
says file one
printf two > said.txt
says "file again" two
sed -e 's/include_str("said.txt")/len(include_bytes("said.txt"))/' -e 's/said() -> str/said() -> int/' main.nili > next
mv next main.nili
says bytes "3 "
printf three > said.txt
says "bytes again" "5 "

# records that are cut off, changed or gone only cost time
find warm -name 'nili-record-*' | grep -q . || fail "no records were kept"
for harm in 'head -c 5000' "tr 'a' 'b'" 'head -c 0'; do
    find warm -name 'nili-record-*' | while read -r f; do
        $harm < "$f" > hurt 2> /dev/null || sh -c "$harm" < "$f" > hurt
        cp hurt "$f"
    done
    echo '// more' >> main.nili
    says "after $harm" "5 "
done

# a program that is no longer big enough has nothing to do with them
{ echo 'import pad;'; echo 'func two() -> int {'; echo '    return 2;'; echo '}'; echo 'func main() {'; echo '    print(two());'; echo '}'; } > main.nili
says big 2
sed 's/import pad;//' main.nili > next
mv next main.nili
says small 2

[ $failed = 0 ] && echo "records tests passed"
exit $failed
