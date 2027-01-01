#!/usr/bin/env python3
# std.term in a console of windows: python3 tests/conpty.py build/nili.exe
import ctypes, os, re, subprocess, sys, tempfile, threading, time
from ctypes import wintypes

nili = os.path.abspath(sys.argv[1])
here = os.path.dirname(os.path.abspath(__file__))
k = ctypes.WinDLL("kernel32", use_last_error=True)
HANDLE = wintypes.HANDLE


class Coord(ctypes.Structure):
    _fields_ = [("x", ctypes.c_short), ("y", ctypes.c_short)]


class Startup(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("names", ctypes.c_void_p * 3), ("sizes", wintypes.DWORD * 8),
                ("show", wintypes.WORD), ("more", wintypes.WORD), ("bytes", ctypes.c_void_p), ("files", HANDLE * 3),
                ("attributes", ctypes.c_void_p)]


class Process(ctypes.Structure):
    _fields_ = [("process", HANDLE), ("thread", HANDLE), ("id", wintypes.DWORD), ("thread_id", wintypes.DWORD)]


k.CreatePseudoConsole.argtypes = [Coord, HANDLE, HANDLE, wintypes.DWORD, ctypes.POINTER(HANDLE)]
k.CreatePseudoConsole.restype = ctypes.c_long
k.ResizePseudoConsole.argtypes = [HANDLE, Coord]
k.ResizePseudoConsole.restype = ctypes.c_long
k.ClosePseudoConsole.argtypes = [HANDLE]
k.ClosePseudoConsole.restype = None
k.InitializeProcThreadAttributeList.argtypes = [ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD,
                                                ctypes.POINTER(ctypes.c_size_t)]
k.UpdateProcThreadAttribute.argtypes = [ctypes.c_void_p, wintypes.DWORD, ctypes.c_size_t, HANDLE, ctypes.c_size_t,
                                        ctypes.c_void_p, ctypes.c_void_p]
k.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.BOOL,
                             wintypes.DWORD, ctypes.c_void_p, wintypes.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p]
k.WaitForSingleObject.argtypes = [HANDLE, wintypes.DWORD]
k.GetExitCodeProcess.argtypes = [HANDLE, ctypes.POINTER(wintypes.DWORD)]
k.TerminateProcess.argtypes = [HANDLE, wintypes.UINT]
k.CreatePipe.argtypes = [ctypes.POINTER(HANDLE), ctypes.POINTER(HANDLE), ctypes.c_void_p, wintypes.DWORD]
k.ReadFile.argtypes = [HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
k.WriteFile.argtypes = k.ReadFile.argtypes


def fine(ok):
    if not ok:
        raise ctypes.WinError(ctypes.get_last_error())


def pipe():
    a, b = HANDLE(), HANDLE()
    fine(k.CreatePipe(ctypes.byref(a), ctypes.byref(b), None, 0))
    return a, b


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as room:
    program = os.path.join(room, "term.exe")
    subprocess.run([nili, "build", os.path.join(here, "tools/term.nili"), "-o", program], check=True)
    their_in, our_in = pipe()
    our_out, their_out = pipe()
    console = HANDLE()
    assert k.CreatePseudoConsole(Coord(100, 30), their_in, their_out, 0, ctypes.byref(console)) == 0

    size = ctypes.c_size_t()
    k.InitializeProcThreadAttributeList(None, 1, 0, ctypes.byref(size))
    attributes = ctypes.create_string_buffer(size.value)
    fine(k.InitializeProcThreadAttributeList(attributes, 1, 0, ctypes.byref(size)))
    # PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
    fine(k.UpdateProcThreadAttribute(attributes, 0, 0x20016, console, ctypes.sizeof(HANDLE), None, None))
    startup = Startup(cb=ctypes.sizeof(Startup), attributes=ctypes.addressof(attributes))
    # STARTF_USESTDHANDLES and none given, or the program gets the files of this script and not the console
    startup.sizes[7] = 0x100
    run = Process()
    show = ctypes.create_unicode_buffer(f'"{program}" all')
    fine(k.CreateProcessW(None, show, None, None, False, 0x80000, None, None, ctypes.byref(startup), ctypes.byref(run)))

    seen = bytearray()

    def reads():
        part, got = ctypes.create_string_buffer(4096), wintypes.DWORD()
        while k.ReadFile(our_out, part, 4096, ctypes.byref(got), None) and got.value:
            seen.extend(part.raw[:got.value])

    threading.Thread(target=reads, daemon=True).start()

    # the console draws what was printed, with moves of the cursor in place of some spaces
    def plain():
        text = bytes(seen).decode(errors="replace")
        text = re.sub(r"\x1b\][^\x07\x1b]*(\x07|\x1b\\)|\x1b\[[0-?]*[ -/]*[@-~]|\x1b.", "", text)
        return re.sub(r"\s", "", text)

    def until(wanted, what):
        end = time.time() + 20
        while wanted.replace(" ", "") not in plain():
            assert time.time() < end, (what, wanted, plain()[-300:], bytes(seen[-300:]))
            time.sleep(0.02)
        del seen[:]

    def types(text):
        data, put = text.encode(), wintypes.DWORD()
        fine(k.WriteFile(our_in, data, len(data), ctypes.byref(put), None))

    try:
        time.sleep(1)
        types("a")
        until("Char('a')", "a letter")
        for typed, key in [
            ("\x1b[A", "Up"), ("\x1b[1;5C", "Right ctrl"), ("\x1b[1;2D", "Left shift"), ("\x1b[3;5~", "Delete ctrl"),
            ("\x1b[15~", "F(5)"), ("\x01", "Ctrl('a') ctrl"), ("\u015f", "Char('\u015f')"),
            ("\x1b[<0;3;2M", "Mouse(term.Mouse { button: Left, action: Press, column: 2, row: 1 })"),
            ("\x1b[<0;3;2m", "Mouse(term.Mouse { button: Left, action: Release, column: 2, row: 1 })"),
            ("\x1b[200~one\rtwo\x1b[201~", 'Paste ["one|two"]'),
        ]:
            types(typed)
            until(key, typed)
        assert k.ResizePseudoConsole(console, Coord(70, 20)) == 0
        until("Resized(term.Size { columns: 70, rows: 20 })", "a new size")
        types("\x03")
        assert k.WaitForSingleObject(run.process, 20000) == 0, "it did not end"
        code = wintypes.DWORD()
        fine(k.GetExitCodeProcess(run.process, ctypes.byref(code)))
        assert code.value == 0, code.value
    finally:
        k.TerminateProcess(run.process, 1)
    print("console tests passed")
    sys.stdout.flush()
    # closing the console can wait for its output to be read, the end of this does it as well
    os._exit(0)
