# several projects in one repo, with one nili.toml that has their packages. $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2" && cd "$2" || exit 1
export XDG_CACHE_HOME="$2/cache" LOCALAPPDATA="$2/cache"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL="$2/gitconfig" LC_ALL=C

# a path of windows has no / in front
case $2 in /*) here=file://$2 ;; *) here=file:///$2 ;; esac

say() {
    echo "> $*"
    "$@"
    echo "exit $?"
}

for v in 1 2; do
    mkdir -p words
    printf 'pub func join(a: str, b: str) -> String { return f"{a}, {b} (v%s)"; }\n' $v > words/words.nili
    (cd words && { [ -d .git ] || git init -q; } && git add . && git commit -qm "$v" && git tag v$v.0.0)
done
mkdir -p repo/server/deep repo/client/src repo/libs/shared repo/alone && cd repo
printf 'projects = ["server", "client", "libs/shared"] # all of them\n' > nili.toml
printf 'name = "server"\n' > server/nili.toml
printf 'name = "client"\nmain = "src/main.nili"\n' > client/nili.toml
printf 'link = ["-L.", "-lm"]\n' > libs/shared/nili.toml
cat > libs/shared/text.nili <<'X'
import words;
import more.sizes;
pub struct Line { text: String }
pub func line(a: str) -> Line { return Line { text: words.join(a, f"{sizes.SIZE}") }; }
func test_line() { assert(line("x").text.starts_with("x, 7")); }
X
mkdir libs/shared/more && echo 'pub SIZE = 7;' > libs/shared/more/sizes.nili
# client looks into server, which has the same types as when server is the program
cat > server/names.nili <<'X'
import shared.text;
pub func hello() -> text.Line { return text.line("hello"); }
func test_hello() { assert(len(hello().text) > 5); }
X
cat > server/main.nili <<'X'
import names;
import shared.text;
import server.names as same;
func show(l: &text.Line) { print("server", l.text); }
func main() { show(&names.hello()); show(&same.hello()); }
X
cat > client/src/main.nili <<'X'
import server.names;
import shared.text;
import near;
func main() { print("client", names.hello().text, text.line("y").text, near.NEAR); }
X
echo 'pub NEAR = "near";' > client/src/near.nili

# a package added in one of them is for all, in the one nili.toml
cd server
say "$nili" add "$here/words@v1.0.0"
cd ..
cat nili.toml nili.lock
ls server
say "$nili" run server/main.nili
say "$nili" run client/src/main.nili
cd server
say "$nili" run
cd deep
say "$nili" run
cd ../../libs/shared
say "$nili" check
say "$nili" check text.nili
cd ../..
say "$nili" check
say "$nili" run
say "$nili" build -o out
say "$nili" build
./server/build/server
./client/build/client
say "$nili" test
say "$nili" test line
say "$nili" test client
cd client
say "$nili" test
say "$nili" add "$here/words"
cd ..
cat nili.lock
say "$nili" run server/main.nili
say "$nili" get client

# a mistake in a file they share is told once
sed 's/SIZE}/SIZES}/' libs/shared/text.nili > text.new && mv libs/shared/text.nili text.old && mv text.new libs/shared/text.nili
say "$nili" check
say "$nili" check --json
mv text.old libs/shared/text.nili

# a project that is not listed is on its own
echo 'name = "alone"' > alone/nili.toml
printf 'import shared.text;\nfunc main() {}\n' > alone/main.nili
cd alone
say "$nili" check
cd ..

wrong() {
    printf '%s\n' "$1" > nili.toml
    say "$nili" check
}
wrong 'projects = ["server", "nothing"]'
wrong 'projects = ["../words"]'
wrong 'projects = ["libs/shared", "shared"]'
printf 'name = "x"\nprojects = ["server"]\n' > nili.toml
say "$nili" check
printf 'projects = ["server", "client", "libs/shared"]\n\n[packages]\nshared = { url = "x", version = "v1.0.0" }\n' > nili.toml
say "$nili" check server/main.nili
printf 'projects = ["server", "client", "libs/shared"]\n' > nili.toml
printf '\n[packages]\nwords = { url = "x", version = "v1.0.0" }\n' >> server/nili.toml
cd client
say "$nili" check
