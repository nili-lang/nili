# NILI_RECORD keeps the inputs of a run that panics, nili replay runs it again on them: the same stdin, environment,
# file and clock, though the file is gone and the environment changed. $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2" && cd "$2" || exit 1
cat > app.nili <<'P'
import std.os;

func main() {
    mut total = 0;
    while let Some(line) = read_line() {
        total += parse_int(line).unwrap_or(0);
    }
    who = os.env("WHO").unwrap_or(String.from("nobody"));
    text = read_file(arg(1)).unwrap_or(String.from("no file"));
    print(f"{total} {who} {text.trim()} {os.now_ms()}");
    if total > 5 {
        panic("too much");
    }
}
P
"$nili" build app.nili -o app || exit 1
echo "kept for the replay" > data.txt
printf '1\n2\n3\n' | WHO=someone NILI_RECORD=crash.rec ./app data.txt > first 2> first_err
echo "exit $?"
cat first_err
rm data.txt
WHO=else "$nili" replay crash.rec app.nili < /dev/null > second 2> second_err
echo "exit $?"
cat second_err
cmp first second > /dev/null && echo "the replay printed the same"
cut -d' ' -f1-6 second
# files looked at and changed in place, a program that was talked to, udp and the current directory
cat > more.nili <<'P'
import std.fs;
import std.net;
import std.os;

func work() -> Result[int, String] {
    ikwid {
        print(fs.size("room.txt")?, fs.modified("room.txt")? > 0, os.current_dir()? != "");
        mut f = fs.edit("room.txt")?;
        print(f.read(3)?, f.position()?, f.write("XY")?, f.seek(0)?, f.read(99)?);
        mut p = os.start(arg(0), &Vec.from([String.from("child")]))?;
        p.write("hello\n")?;
        print(p.read_line()?, p.wait());
        a = net.udp("127.0.0.1", 0)?;
        a.send("packet", "127.0.0.1", a.port)?;
        got = a.receive()?;
        print(got.text, got.host, got.port == a.port);
    }
    return Ok(1);
}

func main() -> int {
    if arg_count() > 1 {
        print(read_line().unwrap().to_upper());
        return 4;
    }
    print(work());
    panic("end");
}
P
"$nili" build more.nili -o more || exit 1
printf '0123456789' > room.txt
NILI_RECORD=more.rec ./more > first 2> /dev/null
cat first
rm room.txt
"$nili" replay more.rec more.nili > second 2> /dev/null
cmp first second && echo "the replay printed the same"
printf 'not a recording\n' > bad.rec
"$nili" replay bad.rec app.nili
echo "exit $?"
printf 'nili recording 1\nC10:2147483648' > large_args.rec
"$nili" replay large_args.rec app.nili
echo "exit $?"
printf 'nili recording 1\nC2:-1' > negative_args.rec
"$nili" replay negative_args.rec app.nili
echo "exit $?"
