#!/bin/sh
# programs with libraries, and what the built-in linker says about a failed link
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# libraries are linked without cc: a shared one with data, a static one with a constructor, one in c++ and an object, by
# name and by path. a cc that always fails comes first, so a build that needs one shows
system=$(uname -s)
cc=cc
cxx="c++ -fPIC"
ar=ar
cpp=-lstdc++
guard=-fstack-protector-all
case $system in
    Darwin) cpp=-lc++ ;;
    *_NT*) cc=clang cxx=clang++ cpp=-lc++ system=Windows guard=; command -v ar > /dev/null 2>&1 || ar=llvm-ar ;;
esac
if command -v $cc > /dev/null 2>&1 && command -v $ar > /dev/null 2>&1; then
    echo 'int shared_data = 30; int shared_value(void) { return shared_data - 20; }' > "$tmp/shared.c"
    echo 'static int ready; int atexit(void (*f)(void)); static void end(void) { }
__attribute__((constructor)) static void start(void) { ready = atexit(end) ? 0 : 2; }
extern int shared_data; static __thread int own = 28;
int static_value(void) { return ready + shared_data * 0 + own++; }' > "$tmp/static.c"
    echo '#include <string>
#include <vector>
#include <stdexcept>
static std::vector<int> items{1, 2, 3};
extern "C" int cpp_value(void) {
    try { throw std::runtime_error("four"); }
    catch (std::exception &e) { return items.size() + std::string(e.what()).size() - 7; }
}' > "$tmp/cpp.cpp"
    echo 'int object_value(void) { return 102; }' > "$tmp/object.c"
    libs=$tmp/libs
    mkdir "$libs" "$tmp/fake"
    case $system in
        Darwin) cc -dynamiclib -install_name "$libs/libshared_one.dylib" "$tmp/shared.c" -o "$libs/libshared_one.dylib" ;;
        Windows) clang -shared "$tmp/shared.c" -o "$libs/shared_one.dll" "-Wl,--out-implib,$libs/libshared_one.dll.a" ;;
        *) cc -shared -fPIC -Wl,-soname,libshared_one.so "$tmp/shared.c" -o "$libs/libshared_one.so" ;;
    esac
    $cc -c -fPIC $guard "$tmp/static.c" -o "$tmp/static.o" && $ar rcs "$libs/libstatic_one.a" "$tmp/static.o"
    $cxx -c "$tmp/cpp.cpp" -o "$tmp/cpp.o" && $ar rcs "$libs/libcpp_one.a" "$tmp/cpp.o"
    $cc -c -fPIC "$tmp/object.c" -o "$tmp/object.o"
    cat > "$tmp/libs.nili" <<'EOF'
extern func shared_value() -> i32;
extern func static_value() -> i32;
extern func object_value() -> i32;
extern func cpp_value() -> i32;
extern func cos(x: float) -> float;
func main() {
    ikwid {
        print(shared_value() + static_value() + object_value() + cpp_value(), cos(0.0));
    }
}
EOF
    printf '#!/bin/sh\necho "this build used cc" >&2\nexit 1\n' > "$tmp/fake/cc"
    chmod +x "$tmp/fake/cc"
    printf '@echo this build used clang 1>&2\r\n@exit /b 1\r\n' > "$tmp/fake/clang.cmd"
    plain=$PATH
    # a build that may not use cc. with none to be found the built-in linker says what is wrong
    own() {
        PATH="$tmp/fake:$plain" "$nili" build "$@" || {
            PATH="$tmp" "$nili" build "$@"
            exit 1
        }
    }
    # libs_program HOW FLAGS..., built by own or by nili as it is
    libs_program() {
        how=$1
        shift
        rm -f "$tmp/libs-out" "$tmp/libs-out.exe"
        $how "$tmp/libs.nili" -o "$tmp/libs-out" "-L$libs" -lshared_one -lstatic_one -lcpp_one "$tmp/object.o" $cpp "$@"
        [ "$(PATH="$libs:$plain" LD_LIBRARY_PATH="$libs" "$tmp/libs-out" | tr -d '\r')" = "142 1.0" ] || {
            echo "FAIL a program with libraries $*" >&2
            exit 1
        }
    }
    libs_program own
    # and one that cc has to do
    case $system in
        Darwin) (export SDKROOT=macosx; libs_program "$nili build") ;;
        *) libs_program "$nili build" -Wl,--gc-sections ;;
    esac
    if "$nili" build "$tmp/libs.nili" -o "$tmp/libs-out" "-L$libs" -lno_such_library > "$tmp/lost" 2>&1; then
        echo "FAIL a library that is not there" >&2
        exit 1
    fi
    grep -q no_such_library "$tmp/lost"

    # what the system itself brings
    case $system in
        Darwin)
            echo 'extern func CFStringGetTypeID() -> uint; extern func sqlite3_libversion_number() -> i32;
func main() { ikwid { print(CFStringGetTypeID() > 0, sqlite3_libversion_number() > 3000000); } }' > "$tmp/system.nili"
            own "$tmp/system.nili" -o "$tmp/system" -Wl,-framework,CoreFoundation -lsqlite3
            [ "$("$tmp/system")" = "true true" ]
            ;;
        Windows)
            echo 'extern func GetSystemMetrics(index: i32) -> i32; extern func timeGetTime() -> u32;
func main() { ikwid { print(GetSystemMetrics(80) >= 0, timeGetTime() >= 0); } }' > "$tmp/system.nili"
            own "$tmp/system.nili" -o "$tmp/system" -luser32 -lwinmm
            [ "$("$tmp/system" | tr -d '\r')" = "true true" ]
            ;;
    esac

    # c calls back on a thread that nili did not start
    cat > "$tmp/apart.c" <<'EOF'
#ifdef _WIN32
#include <windows.h>
struct job { void (*f)(void *); void *data; };
static DWORD WINAPI run(void *p) { struct job *j = p; j->f(j->data); return 0; }
void on_its_own(void (*f)(void *), void *data) {
    struct job j = {f, data};
    HANDLE t = CreateThread(0, 0, run, &j, 0, 0);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
#else
#include <pthread.h>
struct job { void (*f)(void *); void *data; };
static void *run(void *p) { struct job *j = p; j->f(j->data); return 0; }
void on_its_own(void (*f)(void *), void *data) {
    struct job j = {f, data};
    pthread_t t;
    pthread_create(&t, 0, run, &j);
    pthread_join(t, 0);
}
#endif
EOF
    cat > "$tmp/apart.nili" <<'EOF'
// c calls this on a thread that nili did not start
extern func on_its_own(f: extern func(*u8), data: *u8);

struct Node { value: int, name: String }

func deep(n: int) -> int {
    return if n == 0 { 0 } else { deep(n - 1) + 1 };
}

extern func work(data: *u8) {
    total: *int = ptr_from(uint(data));
    mut names: Map[String, int] = Map.new();
    mut list: Vec[Box[Node]] = Vec.new();
    for i in 0..2000 {
        names.insert(f"name {i}", i);
        list.push(box(Node { value: i, name: to_string(i) }));
    }
    mut sum = deep(1000);
    for name, value in names {
        sum += value + len(name) * 0;
    }
    while let Some(node) = list.pop() {
        sum += node.value - len(node.name) * 0;
    }
    ikwid {
        total.write(total.read() + sum);
    }
}

extern func fails(data: *u8) {
    items: Vec[int] = Vec.new();
    print(items[deep(3)]);
}

ikwid func main() {
    mut total = 0;
    for _i in 0..200 {
        on_its_own(work, ptr_from(uint(ptr_to(total))));
    }
    print(total);
    on_its_own(fails, ptr_from(0));
}
EOF
    threads=
    [ "$system" = Linux ] && threads=-lpthread
    $cc -c -fPIC "$tmp/apart.c" -o "$tmp/apart.o"
    "$nili" build "$tmp/apart.nili" -o "$tmp/apart" "$tmp/apart.o" $threads
    status=0
    "$tmp/apart" > "$tmp/apart-out" 2>&1 || status=$?
    if [ $status = 0 ] || ! grep -q '^799800000' "$tmp/apart-out" || ! grep -q 'index 3 out of' "$tmp/apart-out"; then
        echo "FAIL a callback on another thread (exit $status)" >&2
        cat "$tmp/apart-out" >&2
        exit 1
    fi
fi

if [ "$system" != Linux ]; then
    echo 'link tests passed'
    exit 0
fi

# On Linux the built-in linker must explain a failed link even without a C driver.
cat > "$tmp/unresolved.nili" <<'EOF'
extern func nili_test_missing_external() -> int;
func main() {
    ikwid {
        print(nili_test_missing_external());
    }
}
EOF
# a cached object cut short by a power cut is built again
echo 'func main() { print("whole"); }' > "$tmp/whole.nili"
for size in 0 700; do
    XDG_CACHE_HOME="$tmp/cache" "$nili" build "$tmp/whole.nili" -o "$tmp/whole"
    for f in "$tmp"/cache/nili/*.o; do
        head -c $size "$f" > "$tmp/part" && cp "$tmp/part" "$f"
    done
    XDG_CACHE_HOME="$tmp/cache" "$nili" build "$tmp/whole.nili" -o "$tmp/whole"
    [ "$("$tmp/whole")" = whole ]
done

mkdir "$tmp/no-cc"
status=0
PATH="$tmp/no-cc" "$nili" build "$tmp/unresolved.nili" -o "$tmp/unresolved" \
    > "$tmp/link-error" 2>&1 || status=$?
if [ "$status" -ne 1 ] || ! grep -Fq 'undefined symbol: nili_test_missing_external' "$tmp/link-error" ||
    ! grep -Fq 'no C link driver was found' "$tmp/link-error"; then
    printf 'FAIL unresolved external without cc (exit %s)\n' "$status" >&2
    cat "$tmp/link-error" >&2
    exit 1
fi
echo 'link tests passed'
