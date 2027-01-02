# nili build -g: the program still runs, and with gdb or lldb as $3 it stops at some lines and shows the values there.
# addresses change from run to run, so what has one in it is left out
nili=$1
out=$2
"$nili" build dbg.nili -o "$out" -g -O0 || exit 1
"$nili" debug --views > "$out.py"
# gdb on windows doesn't know the /tmp of msys2
views=$(cygpath -m "$out.py" 2> /dev/null || echo "$out.py")
case $3 in
gdb)
    gdb -nx -batch -ex "break dbg.nili:3" -ex "break dbg.nili:21" -ex "break dbg.nili:29" -ex "break dbg.nili:32" -ex "break dbg.nili:62" \
        -ex run -ex "info locals" -ex up -ex "info locals" -ex "print *name.ptr@name.len" -ex "source $views" -ex "clear dbg.nili:3" \
        -ex c -ex "info args" -ex c -ex "info args" -ex "info locals" -ex c -ex "info locals" -ex c -ex "info locals" -ex "print LIMIT" \
        "$out" > "$out.gdb" 2>&1
    # and it writes the ç in the code page there
    [ "$views" = "$out.py" ] || { LC_ALL=C sed "s/$(printf '\347')/ç/" "$out.gdb" > "$out.utf8" && mv "$out.utf8" "$out.gdb"; }
    LC_ALL=C grep -E '^[0-9]+	|^[a-z]+ = |^\$[0-9]+ = ' "$out.gdb" | grep -v 0x | sed "s/	<dbg.*//"
    ;;
lldb)
    lldb --no-lldbinit -b -o "command script import $views" -o "b dbg.nili:21" -o "b dbg.nili:29" -o "b dbg.nili:32" -o "b dbg.nili:62" -o run \
        -o "frame variable" -o c -o "frame variable" -o c -o "frame variable" -o c -o "frame variable" "$out" > "$out.lldb" 2>&1
    LC_ALL=C sed -n -E 's/^\([^=]*\) ([a-z]+ = )(0x[0-9a-f]* )?/\1/p' "$out.lldb"
    ;;
*) "$out" ;;
esac
