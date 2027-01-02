#!/usr/bin/env python3
# nili debug --json, and what an editor does with it: python3 tests/dap.py build/nili
import json, os, queue, subprocess, sys, tempfile, threading, time

nili = os.path.abspath(sys.argv[1])
source = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools", "dap.nili")

said = subprocess.run([nili, "debug", "--json", source], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
if said.returncode and "there is no gdb" in said.stderr:
    print("debug adapter tests skipped, there is no debugger for editors here")
    sys.exit(0)
assert said.returncode == 0, said
plan = json.loads(said.stdout)
adapter, shown = plan["adapter"], bytearray()

terminal = None
if os.name == "posix":
    import pty, termios
    ours, terminal = pty.openpty()

    def reads():
        while True:
            try:
                shown.extend(os.read(ours, 4096))
            except OSError:
                return

    threading.Thread(target=reads, daemon=True).start()
if "tty" in plan:
    adapter = adapter + plan["tty"][:-1] + [plan["tty"][-1] + os.ttyname(terminal)]
run = subprocess.Popen(adapter, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
inbox, log, count = queue.Queue(), [], 0


def receives():
    while True:
        head = b""
        while not head.endswith(b"\r\n\r\n"):
            byte = run.stdout.read(1)
            if not byte:
                return inbox.put(None)
            head += byte
        inbox.put(json.loads(run.stdout.read(int(head.lower().split(b"content-length:")[1].split(b"\r\n")[0]))))


threading.Thread(target=receives, daemon=True).start()


def send(**what):
    global count
    count += 1
    body = json.dumps({"seq": count, **what}).encode()
    run.stdin.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
    run.stdin.flush()
    return count


def until(wanted, what):
    end = time.time() + 60
    while time.time() < end:
        try:
            m = inbox.get(timeout=1)
        except queue.Empty:
            continue
        log.append(m)
        assert m, (what, log[-8:], run.stderr.read())
        # lldb asks for a terminal to start the program in
        if m["type"] == "request" and m["command"] == "runInTerminal":
            a = m["arguments"]
            env = {**os.environ, **{k: v for k, v in (a.get("env") or {}).items() if v is not None}}
            child = subprocess.Popen(a["args"], cwd=a.get("cwd") or None, env=env, stdin=terminal, stdout=terminal, stderr=terminal)
            send(type="response", request_seq=m["seq"], command=m["command"], success=True, body={"processId": child.pid})
        if wanted(m):
            return m
    raise AssertionError((what, log[-8:]))


def ask(command, **arguments):
    seq = send(type="request", command=command, arguments=arguments)
    m = until(lambda m: m["type"] == "response" and m["request_seq"] == seq, command)
    assert m["success"], m
    return m.get("body", {})


def stopped():
    m = until(lambda m: m.get("event") in ("stopped", "terminated"), "a stop")
    assert m["event"] == "stopped", log[-8:]
    thread = m["body"]["threadId"]
    frames = ask("stackTrace", threadId=thread)["stackFrames"]
    # an editor shows the first one that has a file
    ours_only = [f for f in frames if (f.get("source") or {}).get("path", "").endswith("dap.nili")]
    assert ours_only, (m, frames)
    return thread, ours_only


def values(frame):
    out = {}
    for scope in ask("scopes", frameId=frame["id"])["scopes"]:
        if scope["name"] in ("Locals", "Arguments"):
            for v in ask("variables", variablesReference=scope["variablesReference"])["variables"]:
                out[v["name"]] = v["value"]
    return out


try:
    ask("initialize", adapterID="nili", linesStartAt1=True, columnsStartAt1=True, pathFormat="path", supportsRunInTerminalRequest=True)
    launch = send(type="request", command="launch", arguments={**plan["launch"], "program": plan["program"], "args": [] if terminal is not None else ["ann"], "cwd": os.getcwd()})
    until(lambda m: m.get("event") == "initialized", "initialized")
    ask("setBreakpoints", source={"path": source}, breakpoints=[{"line": 6}])
    send(type="request", command="configurationDone", arguments={})
    if terminal is not None:
        time.sleep(1)
        os.write(ours, b"ann\n")
    for i in range(3):
        thread, frames = stopped()
        assert [f["line"] for f in frames[:2]] == [6, 15], frames
        assert values(frames[0])["n"].endswith(str(i * 2)), values(frames[0])
        up = values(frames[1])
        fish = ", ".join(str(n * 2) for n in range(i + 1))
        assert up["i"] == str(i) and up["s"].endswith(f'fish: [{fish}] }}') and "ç" in up["mark"], up
        ask("continue", threadId=thread)
    thread, frames = stopped()
    assert frames[0]["line"] == 18, frames
    if terminal is not None:
        time.sleep(0.3)
        text = shown.decode().replace("\r", "")
        assert "ann 1\nann 2\nann 3\n" in text and "index 7 out of bounds for length 3" in text, text
    ask("continue", threadId=thread)
    until(lambda m: m.get("event") == "terminated", "the end")
    send(type="request", command="disconnect", arguments={"terminateDebuggee": True})
    print("debug adapter tests passed")
finally:
    time.sleep(0.3)
    run.kill()
    run.wait()
    for name in plan["files"]:
        if os.path.exists(name):
            os.remove(name)
