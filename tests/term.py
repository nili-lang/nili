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

    # all there is to ask for: what is held, the mouse, pasted text and a new size
    run = subprocess.Popen([program, "all"], stdin=theirs, stdout=theirs, stderr=theirs, start_new_session=True,
                           preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0))
    seen = until(ours, b"\x1b[?2004h", b"")
    assert seen.endswith(b"\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H\x1b[?1002h\x1b[?1006h\x1b[?2004h"), seen
    long = "seal \u015f " * 2000
    for typed, key in [
        ("\x1b[A", "Up"), ("\x1b[1;2A", "Up shift"), ("\x1b[1;5C", "Right ctrl"), ("\x1b[1;8D", "Left shift alt ctrl"),
        ("\x1b[3;5~", "Delete ctrl"), ("\x1b[1;2P", "F(1) shift"), ("\x1b[Z", "BackTab shift"), ("\x01", "Ctrl('a') ctrl"),
        ("\x1b\x01", "Ctrl('a') alt ctrl"), ("\x1b\u015f", "Alt('\u015f') alt"), ("a", "Char('a')"), ("\x1b[[B", "F(2)"),
        ("\r", "Enter"), ("\n", "Enter ctrl"), ("\x08", "Backspace ctrl"), ("\x7f", "Backspace"), ("\x1f", "Ctrl('/') ctrl"),
        ("\x1b\r", "Enter alt"), ("\x1b[25~", "F(13)"), ("\x1b[34;5~", "F(20) ctrl"),
        ("\x1b[<0;1;1M", "Mouse(term.Mouse { button: Left, action: Press, column: 0, row: 0 })"),
        ("\x1b[<2;300;40m", "Mouse(term.Mouse { button: Right, action: Release, column: 299, row: 39 })"),
        ("\x1b[<48;5;6M", "Mouse(term.Mouse { button: Left, action: Drag, column: 4, row: 5 }) ctrl"),
        ("\x1b[<69;5;6M", "Mouse(term.Mouse { button: WheelDown, action: Press, column: 4, row: 5 }) shift"),
        ("\x1b[200~a\r\x1b[A\x03\u015f\x1b[201~", 'Paste ["a|^[A\x03\u015f"]'),
        ("\x1b[200~\x1b[201~", 'Paste [""]'), (f"\x1b[200~{long}\x1b[201~", f'Paste ["{long}"]'),
    ]:
        # a terminal takes only some of a long text at once
        left = typed.encode()
        while left:
            left = left[os.write(ours, left[:512]):]
            time.sleep(0.002)
        seen = until(ours, b"\r\n", b"")
        assert seen == key.encode() + b"\r\n", (typed, key, seen)
    # the end of a paste may be cut anywhere
    for part in ["\x1b[20", "0~on", "e\x1b[2", "01", "~x"]:
        os.write(ours, part.encode())
        time.sleep(0.005)
    seen = until(ours, b"'x')\r\n", b"")
    assert seen == b'Paste ["one"]\r\nChar(\'x\')\r\n', seen
    # the signal ends the waiting, without it that takes up to a second. a busy machine gets a few tries
    for columns in range(70, 90):
        start = time.monotonic()
        fcntl.ioctl(ours, termios.TIOCSWINSZ, struct.pack("HHHH", 20, columns, 0, 0))
        seen = until(ours, b"\r\n", b"")
        assert seen == b"Resized(term.Size { columns: %d, rows: 20 })\r\n" % columns, seen
        fast = time.monotonic() - start < 0.3
        if fast:
            break
    assert fast, "the signal did not end the waiting"
    os.write(ours, b"\x03")
    seen = until(ours, b"\x1b[?1049l", b"")
    assert seen == b"None None\r\n\x1b[?2004l\x1b[?1006l\x1b[?1002l\x1b[0m\x1b[?25h\x1b[?1049l", seen
    assert run.wait(20) == 0
    print("terminal tests passed")
