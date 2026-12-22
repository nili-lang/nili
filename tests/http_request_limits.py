#!/usr/bin/env python3
"""Exercise the native request reader over TCP using an independent client."""
import select
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path


SERVER = r'''
import std.http;
import std.net;

func respond(conn: &net.TcpStream, code: int, body: &Vec[u8]) {
    headers = Vec.from([http.Header { name: String.from("Connection"), value: String.from("keep-alive") }]);
    http.write_response(conn, code, "Test", &headers, body, i32(1000)).unwrap();
}

func main() {
    using listener = net.tcp_listen("127.0.0.1", u16(0)).unwrap() {
        write_file(arg(1), to_string(listener.local_addr().port)).unwrap();
        for _ in 0..10 {
            using conn = listener.accept_timeout(i32(4000)).unwrap() {
                mut reader = http.request_reader();
                limits = http.RequestLimits { header_bytes: 128, body_bytes: 8 };
                while true {
                    match reader.read_tcp(&conn, &limits, i32(200)) {
                        Ok(req) => {
                            if req.path == "/echo" {
                                respond(&conn, 200, &req.body);
                            } else {
                                mut body: Vec[u8] = Vec.new();
                                for b in req.path.bytes() { body.push(b); }
                                respond(&conn, 200, &body);
                            }
                        }
                        Err(error) => {
                            empty: Vec[u8] = Vec.new();
                            match error {
                                http.RequestError.Closed => {}
                                http.RequestError.Invalid => { respond(&conn, 400, &empty); }
                                http.RequestError.HeadersTooLarge => { respond(&conn, 431, &empty); }
                                http.RequestError.BodyTooLarge => { respond(&conn, 413, &empty); }
                                http.RequestError.TimedOut => { respond(&conn, 408, &empty); }
                                http.RequestError.Io(_) => { respond(&conn, 500, &empty); }
                            }
                            break;
                        }
                    }
                }
            }
        }
    }
}
'''


def reply(stream):
    line = stream.readline()
    assert line.startswith(b'HTTP/1.1 '), line
    status = int(line.split()[1])
    headers = {}
    while True:
        line = stream.readline()
        if line == b'\r\n':
            break
        assert line, (status, headers)
        k, v = line.split(b':', 1)
        headers[k.lower()] = v.strip()
    return status, stream.read(int(headers[b'content-length']))


def check(port):
    def connect():
        return socket.create_connection(('127.0.0.1', port), timeout=2)

    def response(data, half_close=False):
        with connect() as conn:
            conn.sendall(data)
            if half_close:
                conn.shutdown(socket.SHUT_WR)
            with conn.makefile('rb') as stream:
                return reply(stream)

    payload = b'\0\xff\r\nmore'
    with connect() as conn:
        conn.sendall(b'POST /echo HTTP/1.1\r\nContent-Length: 8\r\n\r\n' + payload
                     + b'GET /next HTTP/1.1\r\n\r\nGET /last HTTP/1.1\r\n\r\n')
        with conn.makefile('rb') as stream:
            assert [reply(stream) for _ in range(3)] == [(200, payload), (200, b'/next'), (200, b'/last')]

    head = b'GET /limit HTTP/1.1\r\nX-Test: '
    exact = head + b'x' * (128 - len(head) - 4)
    assert response(exact + b'\r\n\r\n') == (200, b'/limit')
    assert response(exact + b'x\r\n\r\n')[0] == 431
    assert response(b'POST /echo HTTP/1.1\r\nContent-Length: 9\r\n\r\n')[0] == 413
    assert response(b'POST /echo HTTP/1.1\r\nContent-Length: -1\r\n\r\n')[0] == 400
    assert response(b'GET / HTTP/1.1\r\nContent-Length: 0\r\nContent-Length: 0\r\n\r\n')[0] == 400
    assert response(b'POST /echo HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n')[0] == 400
    assert response(b'POST /echo HTTP/1.1\r\nContent-Length: 8\r\n\r\nshort', half_close=True)[0] == 400

    with connect() as conn:
        conn.sendall(b'GET / HTTP/1.1\r\nX-Partial: ')
        for _ in range(16):
            if select.select([conn], [], [], .035)[0]:
                break
            conn.sendall(b'x')
        else:
            raise AssertionError('the request deadline reset on partial progress')
        with conn.makefile('rb') as stream:
            assert reply(stream)[0] == 408

    assert response(b'GET /healthy HTTP/1.1\r\n\r\n') == (200, b'/healthy')


def main(nili):
    with tempfile.TemporaryDirectory(prefix='nili-http-reader-') as temp:
        directory = Path(temp)
        source, executable, port = (directory / name for name in ('server.nili', 'server', 'port'))
        source.write_text(SERVER, encoding='utf-8')
        subprocess.run([nili, 'build', source, '-o', executable], check=True, timeout=10)
        with subprocess.Popen([executable, port]) as server:
            try:
                deadline = time.monotonic() + 5
                while not port.exists() or not port.stat().st_size:
                    if server.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError('test server did not bind')
                    time.sleep(.02)
                check(int(port.read_text()))
                assert server.wait(timeout=5) == 0
            finally:
                if server.poll() is None:
                    server.kill()
    print('HTTP request framing, size limits, pipelining and deadline tests passed')


if __name__ == '__main__':
    main(Path(sys.argv[1] if len(sys.argv) > 1 else 'build/nili').resolve())
