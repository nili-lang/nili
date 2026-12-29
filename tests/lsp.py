# drives nili lsp like an editor would: open a file with an error, fix it, hover, jump, format, shut down
import json, os, pathlib, subprocess, sys, tempfile, urllib.parse

nili = sys.argv[1]
d = tempfile.TemporaryDirectory()
path = os.path.join(d.name, 'çalışma.nili')
uri = pathlib.Path(path).as_uri()
text = 'func twice(n: int) -> int {\n    return n*2 ;\n}\n\nfunc main() {\n    total = twice(2);\n    print(total, missing);\n}\n'
p = subprocess.Popen([nili, 'lsp'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)

def send(obj):
    b = json.dumps(obj).encode()
    p.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b)
    p.stdin.flush()

def recv():
    n = 0
    while True:
        line = p.stdout.readline()
        if line in (b'\r\n', b'\n', b''):
            break
        if line.lower().startswith(b'content-length:'):
            n = int(line.split(b':')[1])
    return json.loads(p.stdout.read(n).decode())

def ask(i, method, params):
    send({'jsonrpc': '2.0', 'id': i, 'method': method, 'params': params})
    return recv().get('result')

caps = ask(1, 'initialize', {'processId': None, 'capabilities': {}})['capabilities']
assert caps['positionEncoding'] == 'utf-16', caps
assert caps['hoverProvider'] and caps['definitionProvider'] and caps['documentFormattingProvider'], caps
send({'jsonrpc': '2.0', 'method': 'textDocument/didOpen',
      'params': {'textDocument': {'uri': uri, 'languageId': 'nili', 'version': 1, 'text': text}}})
diags = recv()['params']['diagnostics']
assert len(diags) == 1 and diags[0]['message'] == "undefined name 'missing'", diags
assert diags[0]['range'] == {'start': {'line': 6, 'character': 17}, 'end': {'line': 6, 'character': 24}}, diags

text = text.replace('missing', 'total')
send({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
      'params': {'textDocument': {'uri': uri, 'version': 2}, 'contentChanges': [{'text': text}]}})
assert recv()['params']['diagnostics'] == []

# a program that passes shows its warnings as warnings
warned = text.replace('    total = twice(2);', '    unused = 1;\n    total = twice(2);')
send({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
      'params': {'textDocument': {'uri': uri, 'version': 3}, 'contentChanges': [{'text': warned}]}})
diags = recv()['params']['diagnostics']
assert len(diags) == 1 and diags[0]['severity'] == 2 and "unused variable 'unused'" in diags[0]['message'], diags
send({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
      'params': {'textDocument': {'uri': uri, 'version': 4}, 'contentChanges': [{'text': text}]}})
assert recv()['params']['diagnostics'] == []

doc = {'uri': uri}
hover = ask(2, 'textDocument/hover', {'textDocument': doc, 'position': {'line': 5, 'character': 14}})
assert 'func twice(n: int) -> int' in hover['contents']['value'], hover
hover = ask(3, 'textDocument/hover', {'textDocument': doc, 'position': {'line': 6, 'character': 12}})
assert 'total: int' in hover['contents']['value'], hover
where = ask(4, 'textDocument/definition', {'textDocument': doc, 'position': {'line': 5, 'character': 14}})
assert where['uri'] == uri and where['range']['start'] == {'line': 0, 'character': 5}, where
edits = ask(5, 'textDocument/formatting', {'textDocument': doc, 'options': {'tabSize': 4, 'insertSpaces': True}})
assert '    return n * 2;\n' in edits[0]['newText'], edits

# All three entry points refuse malformed tokens; neither disk nor an editor buffer gets edits.
initialize = {'jsonrpc': '2.0', 'id': 1, 'method': 'initialize',
              'params': {'protocolVersion': '2025-06-18'}}
initialized = {'jsonrpc': '2.0', 'method': 'notifications/initialized'}
format_request = {'jsonrpc': '2.0', 'id': 2, 'method': 'tools/call',
                  'params': {'name': 'nili_format', 'arguments': {'path': path}}}
mcp_input = ''.join(json.dumps(message) + '\n' for message in (initialize, initialized, format_request))
for version, (malformed, column) in enumerate([
    ('func main( ) {\n    \x00\n}\n', 5),
    ('func main( ) {\n    print(f"{\n}\n', 11),
], start=5):
    raw = malformed.encode()
    with open(path, 'wb') as source:
        source.write(raw)
    diagnostic = f'cannot read the token at line 2, column {column}'
    for flags in ([], ['--check']):
        cli = subprocess.run([nili, 'fmt', *flags, path], capture_output=True, text=True, timeout=10)
        assert cli.returncode == 1 and diagnostic in cli.stderr, cli
    mcp = subprocess.run([nili, 'mcp'], input=mcp_input, capture_output=True, text=True, timeout=10, check=True)
    reply = next(item for item in map(json.loads, mcp.stdout.splitlines()) if item.get('id') == 2)['result']
    assert reply['isError'] and reply['content'][0]['text'] == diagnostic, reply
    send({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
          'params': {'textDocument': {'uri': uri, 'version': version}, 'contentChanges': [{'text': malformed}]}})
    assert recv()['params']['diagnostics'][0]['severity'] == 1
    send({'jsonrpc': '2.0', 'id': version + 1, 'method': 'textDocument/formatting',
          'params': {'textDocument': doc, 'options': {'tabSize': 4, 'insertSpaces': True}}})
    failure = recv()
    assert failure.get('error') == {'code': -32803, 'message': diagnostic} and 'result' not in failure, failure
    with open(path, 'rb') as source:
        assert source.read() == raw

assert ask(8, 'shutdown', None) is None
send({'jsonrpc': '2.0', 'method': 'exit'})
assert p.wait(timeout=10) == 0

# Multi-file unsaved workspace overlays and UTF-16 surrogate-pair column positions.
ws = tempfile.TemporaryDirectory()
util_path = os.path.join(ws.name, 'util.nili')
app_path = os.path.join(ws.name, 'app.nili')
util_uri = pathlib.Path(util_path).as_uri()
app_uri = pathlib.Path(app_path).as_uri()
util_disk = 'pub func helper(x: int) -> int { return x + 1; }\n'
app_text = 'import util;\nfunc main() {\n    s = "😀";\n    print(s, util.helper(1));\n}\n'
with open(util_path, 'w', encoding='utf-8') as f:
    f.write(util_disk)
with open(app_path, 'w', encoding='utf-8') as f:
    f.write(app_text)

p2 = subprocess.Popen([nili, 'lsp'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
def send2(obj):
    b = json.dumps(obj).encode()
    p2.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b)
    p2.stdin.flush()
def recv2():
    n = 0
    while True:
        line = p2.stdout.readline()
        if line in (b'\r\n', b'\n', b''):
            break
        if line.lower().startswith(b'content-length:'):
            n = int(line.split(b':')[1])
    return json.loads(p2.stdout.read(n).decode())
def ask2(i, method, params):
    send2({'jsonrpc': '2.0', 'id': i, 'method': method, 'params': params})
    while True:
        msg = recv2()
        if msg.get('id') == i:
            return msg.get('result')
def wait_diag(target_uri):
    while True:
        msg = recv2()
        if msg.get('method') == 'textDocument/publishDiagnostics' and msg['params']['uri'] == target_uri:
            return msg['params']['diagnostics']

ws_caps = ask2(1, 'initialize', {'processId': None, 'capabilities': {}})['capabilities']
assert ws_caps['positionEncoding'] == 'utf-16', ws_caps

send2({'jsonrpc': '2.0', 'method': 'textDocument/didOpen',
       'params': {'textDocument': {'uri': app_uri, 'languageId': 'nili', 'version': 1, 'text': app_text}}})
assert wait_diag(app_uri) == []

send2({'jsonrpc': '2.0', 'method': 'textDocument/didOpen',
       'params': {'textDocument': {'uri': util_uri, 'languageId': 'nili', 'version': 1, 'text': util_disk}}})
assert wait_diag(util_uri) == []
assert wait_diag(app_uri) == []

# Edit util.nili in memory ONLY (do not save to disk). app.nili must see the new 2-arg signature.
util_edited = 'pub func helper(x: int, y: int) -> int { return x + y; }\n'
send2({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
       'params': {'textDocument': {'uri': util_uri, 'version': 2}, 'contentChanges': [{'text': util_edited}]}})
assert wait_diag(util_uri) == []
app_diags = wait_diag(app_uri)
assert len(app_diags) == 1 and '2 arguments' in app_diags[0]['message'], app_diags

# Update app.nili to pass 2 args; diagnostics clear and hover/definition resolve to the unsaved overlay.
app_fixed = app_text.replace('util.helper(1)', 'util.helper(1, 2)')
send2({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
       'params': {'textDocument': {'uri': app_uri, 'version': 2}, 'contentChanges': [{'text': app_fixed}]}})
# util does not import app, so nothing is said about it again
def next_diag():
    while (msg := recv2()).get('method') != 'textDocument/publishDiagnostics':
        pass
    return msg['params']
assert next_diag() == {'uri': app_uri, 'diagnostics': []}

# keys that come faster than the checks: what is said last is about the last text
for i in range(60):
    send2({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
           'params': {'textDocument': {'uri': app_uri, 'version': 3}, 'contentChanges': [{'text': app_fixed.replace('(1, 2)', f'(1, no{i})')}]}})
told = 0
while True:
    got = next_diag()
    told += 1
    assert got['uri'] == app_uri and len(got['diagnostics']) == 1 and told <= 60, got
    if "'no59'" in got['diagnostics'][0]['message']:
        break

# UTF-16 character column check for a line containing a 4-byte emoji (2 UTF-16 units).
emoji_line = '    print("😀", util.helper(1, 2));'
emoji_app = f'import util;\nfunc main() {{\n{emoji_line}\n}}\n'
send2({'jsonrpc': '2.0', 'method': 'textDocument/didChange',
       'params': {'textDocument': {'uri': app_uri, 'version': 3}, 'contentChanges': [{'text': emoji_app}]}})
assert next_diag() == {'uri': app_uri, 'diagnostics': []}
utf16_col = len(emoji_line[:emoji_line.index('helper')].encode('utf-16-le')) // 2
ov_hover = ask2(2, 'textDocument/hover', {'textDocument': {'uri': app_uri}, 'position': {'line': 2, 'character': utf16_col}})
assert ov_hover and 'helper(x: int, y: int) -> int' in ov_hover['contents']['value'], ov_hover
ov_def = ask2(3, 'textDocument/definition', {'textDocument': {'uri': app_uri}, 'position': {'line': 2, 'character': utf16_col}})
# the : of a windows drive may be written as %3A or as it is
assert ov_def and urllib.parse.unquote(ov_def['uri']) == urllib.parse.unquote(util_uri) and ov_def['range']['start'] == {'line': 0, 'character': 9}, ov_def

# Closing util.nili without saving reverts app.nili back to the on-disk 1-arg signature.
send2({'jsonrpc': '2.0', 'method': 'textDocument/didClose',
       'params': {'textDocument': {'uri': util_uri}}})
assert wait_diag(util_uri) == []
reverted = wait_diag(app_uri)
assert len(reverted) == 1 and '1 arguments' in reverted[0]['message'], reverted

assert ask2(4, 'shutdown', None) is None
send2({'jsonrpc': '2.0', 'method': 'exit'})
assert p2.wait(timeout=10) == 0

# completion. | is the cursor, the rest of the line is as unfinished as it is while someone types
p3 = subprocess.Popen([nili, 'lsp'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
program = '''import std.fs;
struct Item { name: String, price: float }
struct Stack[T] { items: Vec[T] }
enum Shape { Round(int), Flat }
impl Item {
    func new(name: str) -> Item { return Item { name: String.from(name), price: 1.0 }; }
    func total(&self, n: int) -> float { return self.price * float(n); }
}
impl Stack[T] { func top(&self) -> int { return len(self.items); } }
func each[T](x: T, item: Item) { %s }
func work(first: Item, list: Vec[Item], s: str, stack: Stack[int], maybe: Option[int]) {
    mut item = first;
    each(1, Item.new("a"));
    %s
}
func main() { print("hi"); }
'''

def complete(line, generic='print(1);'):
    text = program % (generic, line) if 'import' not in line else line + '\nfunc main() {}\n'
    at = text.index('|')
    before = text[:at]
    uri = 'file:///nowhere/complete.nili'
    body = {'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {'textDocument': {'uri': uri, 'text': before + text[at + 1:]}}}
    where = {'line': before.count('\n'), 'character': len(before.split('\n')[-1].encode('utf-16-le')) // 2}
    for obj in (body, {'jsonrpc': '2.0', 'id': 1, 'method': 'textDocument/completion', 'params': {'textDocument': {'uri': uri}, 'position': where}}):
        b = json.dumps(obj).encode()
        p3.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b)
    p3.stdin.flush()
    while True:
        n = 0
        while (line := p3.stdout.readline()) not in (b'\r\n', b''):
            n = int(line.split(b':')[1])
        got = json.loads(p3.stdout.read(n))
        if got.get('id') == 1:
            return {i['label']: i for i in got['result']}

item = {'name', 'price', 'total'}
for line in ['item.|', 'item.to|', 'print(item.|', 'x = item.|', 'if item.| {', 'if item.|', 'list[0].|', 'item.| = 2.0;', 'print("çok 😀", item.|)',
             'undo { item.| }', 'list.map(func(q: Item) -> int { return q.| });', 'print(f"{item.|}");', 'nope.x(); y: int = "a"; item.|',
             'if item.price > 1.0 {\n    } else if item.|', 'item\n        .|']:
    assert set(complete(line)) == item, (line, complete(line))
assert set(complete('print(1);', 'item.|')) == item
got = complete('item.|')
assert got['name']['detail'] == 'String' and got['total']['detail'] == 'func Item.total(&self, n: int) -> float', got
for line, want, never in [('list.|', 'push map', 'print'), ('s.|', 'split trim', 'push for.split'), ('stack.|', 'items top', 'push'),
                          ('maybe.|', 'unwrap is_some', 'map_err'), ('Shape.|', 'Round Flat', 'print'), ('Item.|', 'new', 'total'),
                          ('fs.|', 'exists File', 'print'), ('ite|', 'item list print Item Shape fs while', 'top total'),
                          ('y: |', 'Item Shape String int', 'print list'), ('x = Item { na|', 'name price', 'total'),
                          ('x = Item { name: item.name.clone(), p| };', 'price', 'name'), ('import std.|', 'json fs', 'print'),
                          ('import |', 'std', 'print')]:
    got = complete(line)
    assert all(w in got for w in want.split()) and not any(w in got for w in never.split()), (line, list(got))
for line in ['"item.|";', '// item.|', 'x = 3.|', 'x = f"item.|";', 'nothing.|']:
    assert complete(line) == {}, (line, complete(line))
p3.stdin.close()
assert p3.wait(timeout=10) == 0

# a length that is far more than what comes is no reason to take that much memory
long = subprocess.run([sys.argv[1], 'lsp'], input=b'Content-Length: 99999999999999999999\r\n\r\n{}', capture_output=True, timeout=10)
assert long.returncode == 0 and long.stderr == b'', long
