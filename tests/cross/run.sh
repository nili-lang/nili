# runs a program of tests/cross.sh and looks at what it says, then loads a library of it
code=0
"$1" "a b" > "$1.said" 2> "$1.errors" || code=$?
tr -d '\r' < "$1.said" | diff tests/cross/main.out - || exit 1
grep -q "division by zero" "$1.errors" || { cat "$1.errors"; exit 1; }
[ $code = 7 ] || { echo "exit $code"; exit 1; }
echo "$1 runs"

# and python loads the library
for python in python3 python; do
    if "$python" -c '' > /dev/null 2>&1; then
        "$python" tests/library/use.py "$2" || exit 1
        break
    fi
done
