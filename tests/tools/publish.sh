# nili publish with a local list, and a gh that only writes down what it was asked. $1 is nili, $2 a directory to work in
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

mkdir -p list/packages bin colors
# github.com is the directory here, so nothing of this leaves the computer
git config --file "$2/gitconfig" "url.$here/list.insteadOf" https://github.com/nili-lang/packages
git config --file "$2/gitconfig" "url.$here/pushed.insteadOf" https://github.com/me/nili-colors
(cd list && git init -q && printf 'about = "x"\nurl = "https://github.com/me/x"\nlicense = "MIT"\nversion = "v1"\ncommit = "%s"\n' 0123456789012345678901234567890123456789 > packages/x.toml && git add . && git commit -qm one)
cat > bin/gh <<'X'
#!/bin/sh
echo "gh $*" >> "$GH_LOG"
case "$*" in
    "api user"*) [ -n "$GH_OUT" ] && exit 1; echo me ;;
    *permissions.push) echo "${GH_PUSH:-false}" ;;
    *forks*) echo me/packages-1 ;;
    *ref/heads/main*) echo 1111111111111111111111111111111111111111 ;;
    *"git/refs -X POST"*) [ -z "$GH_THERE" ] || { echo "Reference already exists" >&2; exit 1; } ;;
    *"?ref="*) [ -n "$GH_OLD" ] && echo 2222 || exit 1 ;;
    *"--input -") cat >> "$GH_LOG"; echo >> "$GH_LOG" ;;
    "pr create"*) echo https://github.com/nili-lang/packages/pull/7 ;;
esac
X
chmod +x bin/gh
bin=$2/bin
# windows starts only an .exe, so there one runs the script
if command -v cygpath > /dev/null; then
    bin=$(cygpath -u "$bin")
    cat > gh.nili <<'X'
import std.os;

func main() -> int {
    mut args = Vec.from([os.env("GH_LOG").unwrap().replace("/log", "/bin/gh")]);
    mut input = String.new();
    for i in 1..arg_count() {
        args.push(arg(i));
        if arg(i) == "--input" {
            while let Some(line) = read_line() {
                input.push(line);
            }
        }
    }
    ikwid {
        done = os.run("sh", &args, input).unwrap();
        print_inline(done.out);
        os.eprint(done.err.trim());
        return done.code;
    }
}
X
    "$nili" build gh.nili -o bin/gh.exe && rm gh.nili
fi
export PATH="$bin:$PATH" GH_LOG="$2/log"

cd colors
say "$nili" publish
echo 'pub RED = 1;' > colors.nili
git init -q && git add . && git commit -qm one
echo more > notes
say "$nili" publish
rm notes
say "$nili" publish
git remote add origin git@github.com:me/nili-colors.git
say "$nili" publish
git tag v0.1.0
say "$nili" publish
echo 'some words' > LICENSE && git add . && git commit -qm two && git tag -f v0.1.0 > /dev/null
say "$nili" publish
echo 'Permission is hereby granted, free of charge, to any person' > LICENSE && git add . && git commit -qm three && git tag -f v0.1.0 > /dev/null
say "$nili" publish
say "$nili" publish "Colors, \"named\" ones"
git clone -q --bare . "$2/pushed" && git -C "$2/pushed" tag -d v0.1.0 > /dev/null
say "$nili" publish "Colors, \"named\" ones"
git -C "$2/pushed" tag v0.1.0
say "$nili" publish "Colors, \"named\" ones" --dry-run
say "$nili" publish "Colors, \"named\" ones" --dry-run --name my-colors
echo n | say "$nili" publish "Colors, \"named\" ones"
echo
cat "$GH_LOG" && rm "$GH_LOG"
echo y | say "$nili" publish "Colors, \"named\" ones"
cat "$GH_LOG" && rm "$GH_LOG"
(export GH_PUSH=true; say "$nili" publish "Colors, \"named\" ones" --yes)
cat "$GH_LOG" && rm "$GH_LOG"
(export GH_THERE=1; say "$nili" publish "Colors, \"named\" ones" --yes)
(export GH_OUT=1; say "$nili" publish "Colors, \"named\" ones")
# on the list by now: nothing to do, then a new version, which needs no words about it
printf 'about = "Named colors"\nurl = "https://github.com/me/nili-colors"\nlicense = "MIT"\nversion = "v0.1.0"\ncommit = "%s"\n' \
    "$(git rev-parse HEAD)" > ../list/packages/colors.toml && (cd ../list && git add . && git commit -qm two)
say "$nili" publish
echo 'pub BLUE = 2;' >> colors.nili && git commit -qam four && git tag v0.2.0 && git push -q "$2/pushed" HEAD v0.2.0 2> /dev/null
rm "$GH_LOG"
(export GH_OLD=1; say "$nili" publish --yes)
cat "$GH_LOG"
# a package that can't be used by others
echo 'nothing(' >> colors.nili && git commit -qam five && git tag v0.3.0
say "$nili" publish
printf '[packages]\nwords = { path = "../words" }\n' > nili.toml && git add . && git commit -qm six && git tag v0.4.0
say "$nili" publish
printf 'name = "std"\n' > nili.toml && git commit -qam seven && git tag v0.5.0 && git remote set-url origin https://github.com/me/other
say "$nili" publish
printf 'name = "colors"\n' > nili.toml && git commit -qam eight && git tag v0.6.0
say "$nili" publish
