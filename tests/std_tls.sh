#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Generate a self-signed cert valid for 127.0.0.1 and localhost, and a second cert for mismatch testing.
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
    -days 1 -subj "/CN=127.0.0.1" -addext "subjectAltName=IP:127.0.0.1,DNS:localhost" >/dev/null 2>&1
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/bad_key.pem" -out "$tmp/bad_cert.pem" \
    -days 1 -subj "/CN=other.invalid" -addext "subjectAltName=DNS:other.invalid" >/dev/null 2>&1

cat > "$tmp/server.nili" <<'EOF'
import std.tls;
import std.os;

func to_bytes(s: str) -> Vec[u8] {
    mut out: Vec[u8] = Vec.new();
    for b in s.bytes() { out.push(b); }
    return out;
}

func main() {
    cert = arg(1);
    key = arg(2);
    port_file = arg(3);
    using listener = tls.listen("127.0.0.1", u16(0), cert, key).unwrap() {
        write_file(port_file, f"{listener.local_port()}").unwrap();
        // A connected but idle peer must time out independently of the accept wait.
        match listener.accept_with_deadlines(i32(4000), i32(150)) {
            Ok(conn) => {
                conn.close();
                panic("idle peer unexpectedly negotiated TLS");
            }
            Err(ex) => {
                match ex {
                    tls.AcceptError.Peer(message) => {
                        if !message.contains("timed out") { panic(message); }
                    }
                    tls.AcceptError.Listener(message) => { panic(message); }
                }
            }
        }
        // Serve a verified connection, then reject an untrusted CA.
        for _ in 0..2 {
            match listener.accept_timeout(i32(5000)) {
                Ok(conn) => {
                    using s = conn {
                        match s.read_timeout(128, i32(2000)) {
                            Ok(data) => {
                                if len(data) > 0 {
                                    reply = to_bytes("tls-pong");
                                    s.write_all(&reply, i32(2000)).unwrap();
                                }
                            }
                            Err(_) => {}
                        }
                    }
                }
                Err(_) => {}
            }
        }
    }
}
EOF

cat > "$tmp/client.nili" <<'EOF'
import std.tls;
import std.text;

func to_bytes(s: str) -> Vec[u8] {
    mut out: Vec[u8] = Vec.new();
    for b in s.bytes() { out.push(b); }
    return out;
}

func main() {
    port = u16(parse_int(arg(1)).unwrap());
    good_ca = arg(2);
    bad_ca = arg(3);

    using s = tls.connect_with_ca("127.0.0.1", port, good_ca, i32(3000)).unwrap() {
        msg = to_bytes("tls-ping");
        s.write_all(&msg, i32(2000)).unwrap();
        reply = s.read_timeout(128, i32(2000)).unwrap();
        if text.from_bytes(&reply).unwrap() != "tls-pong" {
            panic("TLS echo mismatch");
        }
    }

    match tls.connect_with_ca("127.0.0.1", port, bad_ca, i32(2000)) {
        Err(_) => {}
        Ok(s) => {
            s.close();
            panic("TLS accepted untrusted CA / mismatched cert");
        }
    }
    print("std.tls verified loopback and CA rejection passed");
}
EOF

"$nili" build "$tmp/server.nili" -o "$tmp/server"
"$nili" build "$tmp/client.nili" -o "$tmp/client"

"$tmp/server" "$tmp/cert.pem" "$tmp/key.pem" "$tmp/port" &
spid=$!
trap 'kill "$spid" 2>/dev/null || true; rm -rf "$tmp"' EXIT

for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    test -s "$tmp/port" && break
    sleep 0.05
done
port=$(cat "$tmp/port")
python3 - "$port" <<'PY'
import socket
import sys

with socket.create_connection(("127.0.0.1", int(sys.argv[1])), timeout=2) as idle:
    assert idle.recv(1) == b"", "idle TLS connection was not closed"
print("std.tls handshake deadline and peer error isolation passed")
PY
timeout -k 1s 10s "$tmp/client" "$port" "$tmp/cert.pem" "$tmp/bad_cert.pem"
wait "$spid"

# Capability denial checks.
cat > "$tmp/cap_conn.nili" <<'EOF'
import std.tls;
func main() { tls.connect("127.0.0.1", u16(443), i32(10)); }
EOF
cat > "$tmp/cap_listen.nili" <<'EOF'
import std.tls;
func main() { tls.listen("127.0.0.1", u16(0), "c", "k"); }
EOF
status=0
"$nili" caps --deny network --json "$tmp/cap_conn.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> tls.connect"' "$tmp/report"
status=0
"$nili" caps --deny network --json "$tmp/cap_listen.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> tls.listen"' "$tmp/report"

# Freestanding target guard.
status=0
"$nili" build "$tmp/cap_conn.nili" -o "$tmp/bare.o" --freestanding > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 1
test ! -e "$tmp/bare.o"
grep -Fq 'std.tls requires a hosted Linux target' "$tmp/report"

# Non-TLS binary must not gain libssl/libcrypto DT_NEEDED entries.
cat > "$tmp/plain.nili" <<'EOF'
func main() { print("ok"); }
EOF
"$nili" build "$tmp/plain.nili" -o "$tmp/plain"
if llvm-readelf -d "$tmp/plain" | grep -qE 'lib(ssl|crypto)\.so'; then
    printf 'plain binary unexpectedly linked OpenSSL\n' >&2
    exit 1
fi
printf 'std.tls capability, target and --as-needed checks passed\n'
