#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
    -days 1 -subj "/CN=127.0.0.1" -addext "subjectAltName=IP:127.0.0.1,DNS:localhost" >/dev/null 2>&1

cat > "$tmp/http_server.nili" <<'EOF'
import std.net;
import std.http;

func to_bytes(s: str) -> Vec[u8] {
    mut out: Vec[u8] = Vec.new();
    for b in s.bytes() { out.push(b); }
    return out;
}

func main() {
    port_file = arg(1);
    using listener = net.tcp_listen("127.0.0.1", u16(0)).unwrap() {
        write_file(port_file, f"{listener.local_addr().port}").unwrap();
        // Serve: GET /hello, POST /echo, GET /stream (chunked), GET /ws (WebSocket)
        for _ in 0..4 {
            using conn = listener.accept_timeout(i32(5000)).unwrap() {
                req = http.read_request(&conn, i32(3000)).unwrap();
                headers: Vec[http.Header] = Vec.new();
                if req.path == "/hello" {
                    body = to_bytes("hello native http");
                    http.write_response(&conn, 200, "OK", &headers, &body, i32(2000)).unwrap();
                } else if req.path == "/echo" {
                    http.write_response(&conn, 200, "OK", &headers, &req.body, i32(2000)).unwrap();
                } else if req.path == "/stream" {
                    http.write_chunked_start(&conn, 200, "OK", &headers, i32(2000)).unwrap();
                    c1 = to_bytes("chunk-1:");
                    c2 = to_bytes("chunk-2");
                    http.write_chunk(&conn, &c1, i32(2000)).unwrap();
                    http.write_chunk(&conn, &c2, i32(2000)).unwrap();
                    http.write_chunked_end(&conn, i32(2000)).unwrap();
                } else if req.path == "/ws" {
                    http.ws_upgrade(&conn, &req, i32(2000)).unwrap();
                    m1 = http.ws_recv(&conn, i32(2000)).unwrap();
                    http.ws_send(&conn, m1.opcode, &m1.payload, false, i32(2000)).unwrap();
                    m2 = http.ws_recv(&conn, i32(2000)).unwrap();
                    http.ws_send(&conn, m2.opcode, &m2.payload, false, i32(2000)).unwrap();
                    m3 = http.ws_recv(&conn, i32(2000)).unwrap();
                    http.ws_send(&conn, m3.opcode, &m3.payload, false, i32(2000)).unwrap();
                }
            }
        }
    }
}
EOF

cat > "$tmp/https_server.nili" <<'EOF'
import std.tls;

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
        using conn = listener.accept_timeout(i32(5000)).unwrap() {
            conn.read_timeout(4096, i32(2000)).unwrap();
            resp = to_bytes("HTTP/1.1 200 OK\r\nContent-Length: 12\r\nConnection: close\r\n\r\nsecure-hello");
            conn.write_all(&resp, i32(2000)).unwrap();
        }
    }
}
EOF

cat > "$tmp/client.nili" <<'EOF'
import std.http;
import std.text;

func to_bytes(s: str) -> Vec[u8] {
    mut out: Vec[u8] = Vec.new();
    for b in s.bytes() { out.push(b); }
    return out;
}

func main() {
    http_port = u16(parse_int(arg(1)).unwrap());
    https_port = u16(parse_int(arg(2)).unwrap());
    cert = arg(3);
    headers: Vec[String] = Vec.new();

    r1 = http.get(f"http://127.0.0.1:{http_port}/hello", &headers).unwrap();
    if r1.status != 200 || r1.body != "hello native http" {
        panic(f"GET /hello failed: {r1.status} {r1.body}");
    }

    r2 = http.post(f"http://127.0.0.1:{http_port}/echo", &headers, "payload-body").unwrap();
    if r2.status != 200 || r2.body != "payload-body" {
        panic(f"POST /echo failed: {r2.status} {r2.body}");
    }

    r3 = http.get(f"http://127.0.0.1:{http_port}/stream", &headers).unwrap();
    if r3.status != 200 || r3.body != "chunk-1:chunk-2" {
        panic(f"GET /stream failed: {r3.status} {r3.body}");
    }

    using ws = http.ws_connect("127.0.0.1", http_port, "/ws", i32(2000)).unwrap() {
        t_msg = to_bytes("ws-text");
        http.ws_send(&ws, http.WsOpcode.Text, &t_msg, true, i32(2000)).unwrap();
        t_echo = http.ws_recv(&ws, i32(2000)).unwrap();
        if text.from_bytes(&t_echo.payload).unwrap() != "ws-text" {
            panic("WS text echo mismatch");
        }

        mut b_msg: Vec[u8] = Vec.new();
        b_msg.push(u8(0));
        b_msg.push(u8(255));
        b_msg.push(u8(42));
        http.ws_send(&ws, http.WsOpcode.Binary, &b_msg, true, i32(2000)).unwrap();
        b_echo = http.ws_recv(&ws, i32(2000)).unwrap();
        if len(b_echo.payload) != 3 || b_echo.payload[0] != u8(0) || b_echo.payload[1] != u8(255) || b_echo.payload[2] != u8(42) {
            panic("WS binary echo mismatch");
        }

        empty: Vec[u8] = Vec.new();
        http.ws_send(&ws, http.WsOpcode.Close, &empty, true, i32(2000)).unwrap();
        c_echo = http.ws_recv(&ws, i32(2000)).unwrap();
        match c_echo.opcode {
            http.WsOpcode.Close => {}
            _ => { panic("expected WS Close frame"); }
        }
    }

    r4 = http.request_with_ca("GET", f"https://127.0.0.1:{https_port}/secure", &headers, "", cert, i32(3000)).unwrap();
    if r4.status != 200 || r4.body != "secure-hello" {
        panic(f"HTTPS GET failed: {r4.status} {r4.body}");
    }

    print("std.http native HTTP/1.1, chunked, HTTPS and WebSocket tests passed");
}
EOF

"$nili" build "$tmp/http_server.nili" -o "$tmp/http_server"
"$nili" build "$tmp/https_server.nili" -o "$tmp/https_server"
"$nili" build "$tmp/client.nili" -o "$tmp/client"

"$tmp/http_server" "$tmp/http_port" &
hpid=$!
"$tmp/https_server" "$tmp/cert.pem" "$tmp/key.pem" "$tmp/https_port" &
spid=$!
trap 'kill "$hpid" "$spid" 2>/dev/null || true; rm -rf "$tmp"' EXIT

for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    test -s "$tmp/http_port" && test -s "$tmp/https_port" && break
    sleep 0.05
done
hp=$(cat "$tmp/http_port")
sp=$(cat "$tmp/https_port")
PATH="" "$(command -v timeout)" -k 1s 15s "$tmp/client" "$hp" "$sp" "$tmp/cert.pem"
wait "$hpid" || true
wait "$spid" || true
