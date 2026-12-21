# nili build -g: the program still runs, and with gdb as $3, it stops at a line and shows the numbers there
nili=$1
out=$2
"$nili" build dbg.nili -o "$out" -g -O0 || exit 1
if [ -z "$3" ]; then
    "$out"
    exit
fi
gdb -batch -ex "break dbg.nili:3" -ex run -ex "info locals" -ex up -ex "info locals" "$out" > "$out.gdb" 2>&1
LC_ALL=C grep -E '^[0-9]+	|^[a-z]+ = ' "$out.gdb"
