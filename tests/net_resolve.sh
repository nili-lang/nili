#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/resolve.nili" <<'EOF'
import std.net;

func main() {
    v4 = net.resolve("127.0.0.1", net.Family.Ipv4).unwrap();
    v6 = net.resolve("::1", net.Family.Ipv6).unwrap();
    if len(v4) != 1 || v4[0] != "127.0.0.1" || len(v6) != 1 || v6[0] != "::1" {
        panic("numeric resolution produced the wrong address");
    }
    local = net.resolve("localhost", net.Family.Any).unwrap();
    if len(local) < 1 { panic("localhost did not resolve"); }
    for invalid in ["", "localhost\0ignored"] {
        match net.resolve(invalid, net.Family.Any) {
            Err(text) => {
                if !text.contains("without NUL") { panic("wrong host validation error"); }
            }
            Ok(_) => { panic("an invalid host resolved"); }
        }
    }
    if let Ok(_) = net.resolve("127.0.0.1", net.Family.Ipv6) {
        panic("an IPv4-only literal resolved as IPv6");
    }
    print("public native resolver tests passed");
}
EOF
"$nili" build "$tmp/resolve.nili" -o "$tmp/resolve"
timeout -k 1s 10s "$tmp/resolve"

status=0
"$nili" caps --deny network --json "$tmp/resolve.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> net.resolve"' "$tmp/report"
"$nili" docs net > "$tmp/report"
grep -Fq 'func resolve(host: str, family: Family) -> Result[Vec[String], String]' "$tmp/report"
status=0
"$nili" build "$tmp/resolve.nili" -o "$tmp/bare.o" --freestanding > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 1
test ! -e "$tmp/bare.o"
grep -Fq 'std.net requires a hosted Linux target' "$tmp/report"
printf 'resolver capability, docs and target checks passed\n'
