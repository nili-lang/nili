# drives nili lsp like an editor would: open a file with an error, fix it, hover, jump, format, shut down
import json, os, subprocess, sys, tempfile, urllib.parse

nili = sys.argv[1]
d = tempfile.TemporaryDirectory()
path = os.path.join(d.name, 'çalışma.nili')
uri = 'file://' + urllib.parse.quote(path)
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
assert caps['hoverProvider'] and caps['definitionProvider'] and caps['documentFormattingProvider'], caps
send({'jsonrpc': '2.0', 'method': 'textDocument/didOpen',
      'params': {'textDocument': {'uri': uri, 'languageId': 'nili', 'version': 1, 'text': text}}})
diags = recv()['params']['diagnostics']
assert len(diags) == 1 and diags[0]['message'] == "undefined name 'missing'", diags
assert diags[0]['range']['start'] == {'line': 6, 'character': 17}, diags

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
