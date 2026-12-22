# nili run, build, test and check without a file, on a project with a nili.toml. $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2/none" && cd "$2" || exit 1
say() {
    echo "> $*"
    "$@"
    echo "exit $?"
}
"$nili" new demo > /dev/null
cd demo
cat nili.toml .gitignore
say "$nili" run
say "$nili" build
say ./build/demo
say "$nili" build
say "$nili" test
say "$nili" check --json
# main in a directory of its own, tests in more than one file, and all of it from a directory below
mkdir -p src/util sub
rm main.nili
cat > nili.toml <<'EOF'
# mine
name = "demo"   # it
version = '1'
main = "src/app.nili"
link = [
    "-L.", # nothing there
]
EOF
printf 'import a;\nfunc main() { print(a.two(), arg_count()); }\n' > src/app.nili
printf 'import util.b;\npub func two() -> int { return b.one() + 1; }\nfunc test_two() { assert(two() == 2); }\n' > src/a.nili
printf 'pub func one() -> int { return 1; }\nfunc test_one() { assert(one() == 2); }\n' > src/util/b.nili
printf 'import a;\nfunc test_out() { assert(a.two() > 1); }\n' > src/tests.nili
cd sub
say "$nili" run -- x y
say "$nili" test
say "$nili" test --json two
say "$nili" test nope
say "$nili" check
# a file of the project still finds what is next to main
say "$nili" check ../src/a.nili
say "$nili" build -O0 -o ../out
say ../out
cd ..
# mistakes in it are told with their line
for bad in 'nme = "a"' 'name = "a b"' 'link = ["-x"]' 'name = "a' 'name = 3' 'name "a"' 'name = "a" "b"' '[deps]' \
    'name = "a"\nname = "b"' '[packages]\na = "v1"' '[packages]\nA = { url = "u", version = "v1" }' 'main = "x.c"'; do
    printf "$bad\n" > nili.toml
    say "$nili" run
done
say "$nili" test --json
echo 'name = "a"' > nili.toml && touch nili.pkg
say "$nili" run
cd ../none
say "$nili" run
say "$nili" test
