# nili remove, update and tree, packages from a directory, and what happens when packages want different versions.
# $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2" && cd "$2" || exit 1
export XDG_CACHE_HOME="$2/cache" LOCALAPPDATA="$2/cache"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL="$2/gitconfig" LC_ALL=C
# a path of windows has no / in front
case $2 in /*) here=file://$2 ;; *) here=file:///$2 ;; esac
export NILI_PACKAGES="$here/list"

say() {
    echo "> $*"
    "$@"
    echo "exit $?"
}

# version NAME TAG [NEED TAG]...: a new version of a package that prints itself, and what it needs of the others
version() {
    name=$1
    tag=$2
    shift 2
    mkdir -p "$name"
    text="$name $tag"
    : > "$name/head"
    echo '[packages]' > "$name/nili.toml"
    more=
    while [ $# -gt 0 ]; do
        echo "import $1;" >> "$name/head"
        echo "$1 = { url = \"$here/$1\", version = \"$2\" }" >> "$name/nili.toml"
        more="$more {$1.who()}"
        shift 2
    done
    { cat "$name/head"; echo "pub func who() -> String { return f\"($text$more)\"; }"; } > "$name/$name.nili"
    rm "$name/head"
    (cd "$name" && { [ -d .git ] || git init -q; } && git add . && git commit -qm "$tag" && git tag "$tag")
}

version words v1.0.0
version words v1.1.0
version words v1.2.0
version words v2.0.0
version shout v1.0.0 words v1.0.0
version loud v1.0.0 words v1.1.0 shout v1.0.0
version old v1.0.0 words v2.0.0
mkdir -p list/packages app && cd app
printf 'import loud;\n\nfunc main() {\n    print(loud.who());\n}\n' > main.nili

# the oldest version that is new enough for both of them, and not the newest there is
say "$nili" add "$here/shout"
say "$nili" add "$here/loud"
cat nili.toml nili.lock
say "$nili" run
say "$nili" tree
# the program asks for an older one than a package needs
say "$nili" add "$here/words@v1.0.0"
say "$nili" tree
say "$nili" run
# one that others bring along is not for the program itself, nor to remove
say "$nili" remove words
printf 'import words;\n\nfunc main() {\n    print(words.who());\n}\n' > other.nili
say "$nili" run other.nili
say "$nili" run main.nili
say "$nili" remove words
say "$nili" remove nothing
# two that can't agree, until the program says which
say "$nili" add "$here/old"
say "$nili" add "$here/words@v2.0.0"
say "$nili" remove loud
say "$nili" remove shout
say "$nili" add "$here/old"
cat nili.toml
say "$nili" remove words
say "$nili" remove old
cat nili.toml
ls

# newer versions, but not those that are made for other code
printf '[packages]\nwords = { url = "%s", version = "v1.0.0" } # mine\nshout = { url = "%s", version = "v1.0.0" }\n' "$here/words" "$here/shout" > nili.toml
say "$nili" get
say "$nili" update --check
say "$nili" update shout
say "$nili" update
say "$nili" update
say "$nili" update nothing
cat nili.toml
# a branch goes to its newest commit
branch=$(cd ../loud && git branch --show-current)
git -C ../loud branch "a/$branch" v1.0.0
printf '[packages]\nloud = { url = "%s", version = "%s" }\n' "$here/loud" "$branch" > nili.toml
say "$nili" get
(cd .. && version loud v1.1.0)
say "$nili" get
say "$nili" update
say "$nili" run

# the version in nili.toml was changed by hand, a build does not guess
printf '[packages]\nwords = { url = "%s", version = "v1.1.0" }\n' "$here/words" > nili.toml
say "$nili" run other.nili
say "$nili" get
say "$nili" run other.nili

# a file of the cache that somebody changed
file=$(ls "$2"/cache/nili/pkg/words/v1.1.0-*/words.nili)
sed 's/words v1/WORDS v1/' "$file" > changed && cat changed > "$file" && rm changed
say "$nili" run other.nili
say "$nili" get
say "$nili" run other.nili
# only written again
cat "$file" > same && sleep 1 && cat same > "$file" && rm same
say "$nili" run other.nili
rm "$file"
say "$nili" run other.nili
say "$nili" get

# a package from a directory is what is there right now
cp -r ../words ../mine && mv ../mine ../words-dev && mkdir ../dev && mv ../words-dev ../dev/words
echo 'pub func who() -> String { return String.from("not in git yet"); }' > ../dev/words/words.nili
say "$nili" add ../dev/words
cat nili.toml
say "$nili" run other.nili
say "$nili" tree
mkdir deep && cd deep
say "$nili" add ../../dev/words/
cd ..
cat nili.toml
say "$nili" add ../shout
say "$nili" run other.nili
say "$nili" update
say "$nili" add ../nowhere
say "$nili" add .
say "$nili" add words@v1.2.0
cat nili.toml
mv ../dev ../gone
printf '[packages]\nwords = { path = "../dev/words" }\n' > nili.toml
say "$nili" get
say "$nili" run other.nili
printf '[packages]\nwords = { path = "../dev/words", version = "v1.0.0" }\n' > nili.toml
say "$nili" get
# somebody else's directory is of no use
printf '[packages]\nwords = { path = "../words" }\n' > ../loud/nili.toml && (cd ../loud && git commit -qam path && git tag v1.2.0)
rm nili.toml nili.lock
say "$nili" add "$here/loud@v1.2.0"
# a newer nili can have more keys, in a package that is no mistake
printf 'color = "blue"\nkinds = ["a", "b"]\n\n[packages]\nwords = { url = "%s", version = "v1.0.0", sum = "x" }\n' "$here/words" > ../loud/nili.toml
(cd ../loud && git commit -qam keys && git tag v1.3.0)
say "$nili" add "$here/loud@v1.3.0"
