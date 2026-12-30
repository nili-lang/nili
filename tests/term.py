#!/usr/bin/env python3
# std.term in a terminal of its own: python3 tests/term.py build/nili
import fcntl, os, pty, select, struct, subprocess, sys, tempfile, termios, time

nili = os.path.abspath(sys.argv[1])
here = os.path.dirname(os.path.abspath(__file__))


def until(fd, wanted, seen):
    end = time.time() + 20
    while wanted not in seen:
        assert time.time() < end, (wanted, seen)
        if select.select([fd], [], [], 0.1)[0]:
            try:
                seen += os.read(fd, 4096)
            except OSError:  # linux says that the other end is gone like this
                break
    assert wanted in seen, (wanted, seen)
    return seen


with tempfile.TemporaryDirectory() as room:
    program = os.path.join(room, "term")
    subprocess.run([nili, "build", os.path.join(here, "tools/term.nili"), "-o", program], check=True)
    ours, theirs = pty.openpty()
    fcntl.ioctl(theirs, termios.TIOCSWINSZ, struct.pack("HHHH", 33, 101, 0, 0))
    before = termios.tcgetattr(theirs)
    run = subprocess.Popen([program], stdin=theirs, stdout=theirs, stderr=theirs, start_new_session=True)
    seen = until(ours, b"password: ", b"")
    assert b"101 33 true true" in seen, seen
    time.sleep(0.3)
    os.write(ours, "se\u00e4x\x7fl\r".encode())
    seen = until(ours, b"true\r\n", until(ours, b"got ", seen).split(b"got ")[1])
    assert seen.startswith('Some("se\u00e4l")\r\n\x1b[?1049h\x1b[?25l'.encode()), seen

    # what is typed, and the keys it is
    for typed, key in [
        ("a", 'Char(\'a\')'), ("\u015f", "Char('\u015f')"), ("\U0001f9ad", "Char('\U0001f9ad')"), (" ", "Char(' ')"),
        ("\r", "Enter"), ("\t", "Tab"), ("\x7f", "Backspace"), ("\x1b", "Escape"), ("\x01", "Ctrl('a')"),
        ("\x1bx", "Alt('x')"), ("\x1b[A", "Up"), ("\x1bOB", "Down"), ("\x1b[1;5C", "Right"), ("\x1b[D", "Left"),
        ("\x1b[H", "Home"), ("\x1b[4~", "End"), ("\x1b[5~", "PageUp"), ("\x1b[6~", "PageDown"), ("\x1b[2~", "Insert"),
        ("\x1b[3~", "Delete"), ("\x1b[Z", "BackTab"), ("\x1bOP", "F(1)"), ("\x1b[15~", "F(5)"), ("\x1b[24~", "F(12)"),
        ("\x1b[99~q", "Char('q')"),
    ]:
        os.write(ours, typed.encode())
        seen = until(ours, b"\r\n", b"")
        assert seen == key.encode() + b"\r\n", (typed, key, seen)
    # a key that comes in two pieces, and several at once. a busy machine may pause for longer than the GAP of 40 ms in
    # std.term, and then it is right to see two keys, so only a try that was fast enough counts
    for _ in range(100):
        start = time.monotonic()
        os.write(ours, b"\x1b[")
        time.sleep(0.005)
        os.write(ours, b"Aab")
        fast = time.monotonic() - start < 0.04
        seen = until(ours, b"'b')\r\n", b"")
        if fast:
            break
    assert fast and seen == b"Up\r\nChar('a')\r\nChar('b')\r\n", (fast, seen)

    # the panic is said on the screen from before, and the terminal is as it was
    os.write(ours, b"\x03")
    seen = until(ours, b"length 1", b"")
    assert seen.startswith(b"Ctrl('c')\r\nNone\r\n"), seen
    assert seen.index(b"\x1b[?1049l") < seen.index(b"panic at"), seen
    assert run.wait(20) == 101
    after = termios.tcgetattr(theirs)
    # the kernel of macos sets this one by itself when lines come back, until the next read
    after[3] &= ~getattr(termios, "PENDIN", 0)
    before[3] &= ~getattr(termios, "PENDIN", 0)
    assert after == before, (after, before)
    print("terminal tests passed")
