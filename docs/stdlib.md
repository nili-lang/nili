# Standard library and runtime boundaries

This document records the public API inventory, ownership/error conventions, and dependency order for Nili's embedded runtime and standard library. Existing public names are preserved without renames.

## Dependency order

| Layer | Module | Responsibility |
|---|---|---|
| Core runtime | `runtime/core.nili` | `String`, `Vec`, `Map`, `Box`, `Option`, `Result`, checked heap growth, UTF-8 char decoding and slice views. |
| Host runtime | `runtime/os.nili`, `runtime/posix_process.nili`, `runtime/{linux,macos,windows}.nili` | Panics, stdio/args, `read_file`/`write_file`, argv-native process execution, record/replay tape, thread startup. |
| C bindings | `std/c.nili` | Low-level `ikwid` extern declarations for libm, process, file, and runtime helpers. |
| Pure core | `std/math.nili`, `std/vec.nili`, `std/text.nili` | Math constants/functions, generic `Vec` algorithms, text joining/padding/lines, strict UTF-8 decoding, and hex encoding/decoding. |
| Data format | `std/json.nili` | Recursive JSON parser/writer with nesting depth limit (`MAX_DEPTH = 500`) and path lookup helpers. |
| OS and paths | `std/os.nili` | `eprint`, `exit`, `env`, `env_or`, `temp_dir`, `remove_file`, `path_join`/`path_dir`/`path_base`/`path_ext`, `now_ms`, `run`, `shell`. |
| Deterministic PRNG | `std/random.nili` | Seeded `xorshift64*` generator (`new`, `from_time`, `next`, `below`, `between`, `fraction`, `coin`). |
| Concurrency | `std/thread.nili` | `cores`, `each`, `map`, `both` over host threads with serial fallback on startup failure. |
| Native networking (Linux) | `std/net.nili` | `resolve`, `resolve_addrs`, `SocketAddr`, owned `TcpListener`, `TcpStream`, `UdpSocket`, and `UdpDatagram` with deadlines. |
| Native TLS (Linux) | `std/tls.nili` | OpenSSL TLS 1.2/1.3 client and server (`TlsStream`, `TlsListener`, `connect`, `connect_with_ca`, `listen`) with certificate and hostname verification. |
| HTTP & WebSocket (Linux) | `std/http.nili` | Native HTTP/1.1 client/server (`get`, `post`, `request`, `request_with_ca`, `read_request`, `write_response`), chunked streaming, HTTPS over `std.tls`, and RFC 6455 WebSocket (`ws_connect`, `ws_upgrade`, `ws_send`, `ws_recv`) without `curl`. |

## Ownership and borrowing conventions

- **Borrowed inputs**: Read-only functions accept `str` or `&T` / `&Vec[T]` so callers keep ownership (`text.from_bytes(bytes: &Vec[u8])`, `text.to_hex(bytes: &Vec[u8])`, `text.from_hex(text: str)`, `os.path_join(base: str, part: str)`, `os.run(program: str, args: &Vec[String], input: str)`). `std/*` consistently borrows owned collections as `&Vec[T]`, while `[]T` is used for fixed-array slices.
- **In-place mutation**: Functions that modify a collection take `&mut Vec[T]` (`vec.sort`, `vec.sort_by`, `vec.reverse`, `vec.retain`).
- **Owned returns**: Constructors, decoders, transformers, and path helpers return owned values (`String`, `Vec[u8]`, `Vec[String]`, `Output`, `Json`).

## Error and absence conventions

- **`Result[T, String]`**: Fallible I/O, process launch, file removal, UTF-8 decoding, hex decoding, and JSON parsing return descriptive `Err(String)` values (`os.run`, `os.remove_file`, `text.from_bytes`, `text.from_hex`, `json.parse`, `read_file`, `write_file`).
- **`Option[T]`**: Absence and lookup return `None` when not found (`os.env`, `vec.index_of`, `vec.find`, `vec.min_at`, `vec.max_at`, `json.*_at`).
- **`panic`**: Reserved for unrecoverable allocation failure (OOM), bounds violations, and invalid numeric preconditions (`Random.below(n)` with `n <= 0`).

## Linux native networking, TLS, HTTP and WebSocket

`net.resolve(host: str, family: Family) -> Result[Vec[String], String]` borrows the host and returns owned numeric addresses. `net.resolve_addrs(host: str, port: u16, family: Family) -> Result[Vec[SocketAddr], String]` returns owned socket endpoints. Owned handles (`TcpListener`, `TcpStream`, `UdpSocket`, `TlsListener`, `TlsStream`) hide their file descriptors and OpenSSL pointers in `private` fields, enforce move semantics, and support `using` via consuming `close(self)`. All socket and TLS I/O accepts monotonic millisecond deadlines (`timeout_ms < 0` waits without a deadline, `0` returns immediately when not ready). Resolution follows the system's libc/NSS configuration and may block; socket deadlines do not bound it. Importing `std.net` or `std.tls` requires hosted Linux; the Linux linker adds OpenSSL under `--as-needed` so non-TLS binaries gain no OpenSSL dependencies. `nili caps` counts `std.net`, `std.tls`, `http.get/post/request/request_with_ca`, and `http.ws_connect` as `network`.

For HTTP servers, create one `http.request_reader()` per connection and call `read_tcp` or `read_tls` with `http.request_limits()` or a custom `RequestLimits`. Defaults are 64 KiB for the request line and headers and 8 MiB for the body. A positive timeout covers the whole request, including the body. The reader retains read-ahead for the next request. An absent `Content-Length` means an empty body; duplicate lengths and request `Transfer-Encoding` are rejected. Close the connection after a framing or read error. The one-shot `http.read_request` convenience function does not retain read-ahead between calls.

`TlsListener.accept_with_deadlines(accept_ms, handshake_ms)` bounds the TCP accept and peer handshake separately. `AcceptError.Peer` means the failed peer has been closed and the listener remains open. `AcceptError.Listener` reports a listening-socket or local setup error. `accept_timeout` remains available with one duration for both phases and a string error.

An owned `http.Stream` is either `Stream.Tcp` or `Stream.Tls`; closing it closes the underlying socket. Use `RequestReader.read_stream` and the stream's `write_response` or `write_chunked_*` methods to share an HTTP/1.1 handler across transports. Chunked responses manage their own framing headers and close the connection after the zero-length terminal chunk.

For server WebSockets on either transport, validate the HTTP request with `http.ws_handshake` and send the accepted upgrade with `Stream.ws_upgrade`. Do not upgrade if `RequestReader.has_read_ahead()` is true: the client must wait for the `101` response before sending frames. After upgrade, `Stream.ws_recv` assembles fragmented messages, requires client masks, answers Ping and validates text and Close payloads. It caps each incoming message at 8 MiB. `Stream.ws_send` emits unmasked server frames. The caller should echo an incoming Close and close the stream; the legacy TCP helpers remain available.

## Randomness and cryptography boundary

- `std.random` is strictly a **deterministic non-cryptographic PRNG** (`xorshift64*`) suitable for games, simulations, and reproducible tests. It must not be used for keys, tokens, nonces, or secrets.
- Cryptographic randomness, hashing, and TLS belong in vetted OS/library integrations (planned alongside NILI-160), not hand-rolled primitives.

## Host verification status

- **Linux x86-64**: Verified via `tests/run/stdlib_boundaries.nili`, `tests/run.sh`, `tests/tools.sh`, `tests/process_argv.sh`, and `tests/thread_attrs.sh`.
- **macOS / Windows**: `NOT_VERIFIED` on native hosts (see [TEST_MATRIX.md](../TEST_MATRIX.md)).
