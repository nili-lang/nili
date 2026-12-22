#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/net_io.nili" <<'EOF'
import std.net;

func make_bytes(text: str) -> Vec[u8] {
    mut out: Vec[u8] = Vec.new();
    for b in text.bytes() {
        out.push(b);
    }
    return out;
}

func bytes_eq(a: &Vec[u8], text: str) -> bool {
    want = text.bytes();
    if len(a) != len(want) { return false; }
    for i in 0..len(want) {
        if a[i] != want[i] { return false; }
    }
    return true;
}

func test_tcp(host: str, expect_v6: bool) {
    using listener = net.tcp_listen(host, u16(0)).unwrap() {
        addr = listener.local_addr();
        if addr.port == u16(0) { panic("expected ephemeral port"); }
        if expect_v6 {
            if !addr.is_ipv6() { panic("expected IPv6 listener"); }
        } else {
            if !addr.is_ipv4() { panic("expected IPv4 listener"); }
        }

        match listener.accept_timeout(i32(15)) {
            Err(msg) => {
                if !msg.contains("timed out") { panic(f"expected accept timeout, got: {msg}"); }
            }
            Ok(_) => { panic("idle listener accepted a connection"); }
        }

        using client = net.tcp_connect_timeout(host, addr.port, i32(500)).unwrap() {
            using server = listener.accept_timeout(i32(500)).unwrap() {
                if client.peer_addr().port != addr.port { panic("client peer port mismatch"); }
                if server.local_addr().port != addr.port { panic("server local port mismatch"); }
                if expect_v6 {
                    if !client.peer_addr().is_ipv6() || !server.peer_addr().is_ipv6() {
                        panic("expected IPv6 TCP endpoints");
                    }
                } else {
                    if !client.peer_addr().is_ipv4() || !server.peer_addr().is_ipv4() {
                        panic("expected IPv4 TCP endpoints");
                    }
                }

                match server.read_timeout(64, i32(15)) {
                    Err(msg) => {
                        if !msg.contains("timed out") { panic(f"expected read timeout, got: {msg}"); }
                    }
                    Ok(_) => { panic("idle TCP stream returned data"); }
                }

                payload = make_bytes("hello nili tcp");
                wrote = client.write_all(&payload, i32(500)).unwrap();
                if wrote != len(payload) { panic("short write_all"); }
                got = server.read_timeout(64, i32(500)).unwrap();
                if !bytes_eq(&got, "hello nili tcp") { panic("TCP payload mismatch"); }

                reply = make_bytes("pong");
                server.write_all(&reply, i32(500)).unwrap();
                got_reply = client.read_timeout(64, i32(500)).unwrap();
                if !bytes_eq(&got_reply, "pong") { panic("TCP reply mismatch"); }

                client.shutdown_write().unwrap();
                eof = server.read_timeout(64, i32(500)).unwrap();
                if len(eof) != 0 { panic("expected EOF after shutdown_write"); }
            }
        }
    }

    // Refuse check on a listener port that is already closed.
    mut closed_port = u16(0);
    using temp = net.tcp_listen(host, u16(0)).unwrap() {
        closed_port = temp.local_addr().port;
    }
    match net.tcp_connect_timeout(host, closed_port, i32(250)) {
        Err(_) => {}
        Ok(_) => { panic("connected to closed port"); }
    }
}

func test_udp(host: str, expect_v6: bool) {
    using a = net.udp_bind(host, u16(0)).unwrap() {
        using b = net.udp_bind(host, u16(0)).unwrap() {
            addr_a = a.local_addr();
            addr_b = b.local_addr();
            if addr_a.port == u16(0) || addr_b.port == u16(0) { panic("expected ephemeral UDP port"); }
            if expect_v6 {
                if !addr_a.is_ipv6() || !addr_b.is_ipv6() { panic("expected IPv6 UDP sockets"); }
            } else {
                if !addr_a.is_ipv4() || !addr_b.is_ipv4() { panic("expected IPv4 UDP sockets"); }
            }

            match b.recv_from(64, i32(15)) {
                Err(msg) => {
                    if !msg.contains("timed out") { panic(f"expected UDP timeout, got: {msg}"); }
                }
                Ok(_) => { panic("idle UDP socket received data"); }
            }

            msg = make_bytes("hello nili udp");
            sent = a.send_to(&msg, &addr_b, i32(500)).unwrap();
            if sent != len(msg) { panic("UDP send_to length mismatch"); }
            packet = b.recv_from(64, i32(500)).unwrap();
            if !bytes_eq(&packet.data, "hello nili udp") { panic("UDP payload mismatch"); }
            if packet.from.port != addr_a.port { panic("UDP sender port mismatch"); }
            if expect_v6 {
                if !packet.from.is_ipv6() { panic("expected IPv6 UDP sender"); }
            } else {
                if !packet.from.is_ipv4() { panic("expected IPv4 UDP sender"); }
            }
        }
    }
}

func test_invalid() {
    for bad in ["", "127.0.0.1\0bad"] {
        if let Ok(_) = net.tcp_listen(bad, u16(0)) { panic("invalid host listened"); }
        if let Ok(_) = net.tcp_connect_timeout(bad, u16(80), i32(50)) { panic("invalid host connected"); }
        if let Ok(_) = net.udp_bind(bad, u16(0)) { panic("invalid host udp_bind"); }
    }
}

func main() {
    test_invalid();
    test_tcp("127.0.0.1", false);
    test_tcp("::1", true);
    test_udp("127.0.0.1", false);
    test_udp("::1", true);
    print("std.net IPv4/IPv6 TCP and UDP tests passed");
}
EOF

"$nili" build "$tmp/net_io.nili" -o "$tmp/net_io"
timeout -k 1s 15s "$tmp/net_io"

cat > "$tmp/cap_listen.nili" <<'EOF'
import std.net;
func main() { net.tcp_listen("127.0.0.1", u16(0)); }
EOF
cat > "$tmp/cap_connect.nili" <<'EOF'
import std.net;
func main() { net.tcp_connect_timeout("127.0.0.1", u16(1), i32(10)); }
EOF
cat > "$tmp/cap_udp.nili" <<'EOF'
import std.net;
func main() { net.udp_bind("127.0.0.1", u16(0)); }
EOF

status=0
"$nili" caps --deny network --json "$tmp/cap_listen.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> net.tcp_listen"' "$tmp/report"

status=0
"$nili" caps --deny network --json "$tmp/cap_connect.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> net.tcp_connect_timeout"' "$tmp/report"

status=0
"$nili" caps --deny network --json "$tmp/cap_udp.nili" > "$tmp/report" || status=$?
test "$status" -eq 1
grep -Fq '"what":"network","denied":true,"calls":"main -> net.udp_bind"' "$tmp/report"
printf 'std.net capability checks passed\n'
