#!/usr/bin/env python3
"""Check MCP negotiation and tool schema errors against the real stdio server."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def check(nili, directory):
    path = directory / 'echo.nili'
    path.write_text('func main() { print(arg(1)); print(arg(2)); }\n', encoding='utf-8')
    wanted = '2025-06-18'
    lines = []

    def request(id_, method, params=None):
        message = {'jsonrpc': '2.0', 'id': id_, 'method': method}
        if params is not None:
            message['params'] = params
        lines.append(json.dumps(message))

    def call(id_, name, **arguments):
        request(id_, 'tools/call', {'name': name, 'arguments': arguments})

    request('fallback', 'initialize', {'protocolVersion': '2099-01-01'})
    lines.append('{"jsonrpc":"2.0","method":"notifications/initialized"}')
    request('matching', 'initialize', {'protocolVersion': wanted})
    request('bad-version', 'initialize', {'protocolVersion': []})
    request('missing-version', 'initialize', {})
    request('list', 'tools/list')
    call('valid', 'nili_run', path=str(path), args=['', 'ç'])
    request('omitted-args', 'tools/call', {'name': 'nili_docs'})
    request('bad-object', 'tools/call', {'name': 'nili_docs', 'arguments': None})
    request('bad-name', 'tools/call', {'name': False})
    call('unknown-tool', 'no_such_tool')
    call('missing-path', 'nili_check')
    call('bad-path', 'nili_check', path=14)
    call('bad-module', 'nili_docs', module=[])
    call('bad-args', 'nili_run', path=str(path), args='string')
    call('bad-element', 'nili_run', path=str(path), args=['yes', None])
    call('bad-input', 'nili_run', path=str(path), input=True)
    call('bad-deny', 'nili_caps', path=str(path), deny={})
    for i, line in enumerate((1.5, '1', 0, -1, 2**60)):
        call(f'bad-line-{i}', 'nili_info', path=str(path), line=line, column=6)
    call('missing-column', 'nili_info', path=str(path), line=1)
    call('missing-file', 'nili_outline', path=str(directory / 'not-there.nili'))
    request(False, 'ping')
    lines.append('{"jsonrpc":"2.0", "method":')
    request(9_007_199_254_740_993, 'ping')

    done = subprocess.run([nili, 'mcp'], input='\n'.join(lines) + '\n', text=True,
                          capture_output=True, check=True, timeout=15)
    messages = [json.loads(line) for line in done.stdout.splitlines()]
    assert len(messages) == len(lines) - 1, done.stdout
    assert [m['error']['code'] for m in messages if m['id'] is None] == [-32600, -32700]
    by_id = {m['id']: m for m in messages if m['id'] is not None}
    for id_ in ('matching', 'fallback'):
        assert by_id[id_]['result']['protocolVersion'] == wanted, by_id[id_]
    for id_, message in by_id.items():
        if isinstance(id_, str) and id_.startswith(('bad-', 'missing-', 'unknown-')) and id_ != 'missing-file':
            assert 'result' not in message and message['error']['code'] == -32602, message
    schemas = {t['name']: t['inputSchema'] for t in by_id['list']['result']['tools']}
    assert set(schemas) == {'nili_check', 'nili_run', 'nili_test', 'nili_format', 'nili_docs',
                            'nili_outline', 'nili_info', 'nili_caps'}, schemas
    assert schemas['nili_run']['properties']['args']['items']['type'] == 'string'
    assert set(schemas['nili_info']['required']) == {'path', 'line', 'column'}
    assert schemas['nili_info']['properties']['line']['minimum'] == 1
    assert not by_id['omitted-args']['result']['isError']
    assert by_id['missing-file']['result']['isError'], by_id['missing-file']
    valid = by_id['valid']['result']
    assert not valid['isError']
    assert json.loads(valid['content'][0]['text'])['stdout'] == '\nç\n', valid
    assert by_id[9_007_199_254_740_993]['result'] == {}, messages


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='nili-mcp-') as tmp:
        check(Path(sys.argv[1] if len(sys.argv) > 1 else 'build/nili').resolve(), Path(tmp))
    print('MCP version and argument tests passed')
