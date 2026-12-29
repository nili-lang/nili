# nili lsp on a project of a few files: where a name is used, a new name for it, parameter hints and the outline
import json, os, pathlib, subprocess, sys, tempfile, time

d = tempfile.TemporaryDirectory()
root = pathlib.Path(d.name).resolve() / 'my çalışma'
files = {
    'nili.toml': 'name = "app"\nmain = "src/main.nili"\n',
    'src/main.nili': '''import shapes;
import std.json;

struct Dog { name: String }
struct Pair[T] { left: T, right: T }

trait Loud {
    func shout(&self) -> String;
    func twice(&self) -> String { return f"{self.shout()}{self.shout()}"; }
}

impl Loud for Dog {
    func shout(&self) -> String { return self.name.to_upper(); }
}

impl Pair[T] {
    func first(&self) -> int { return 1; }
}

func largest[T: Ord](left: T, right: T) -> T {
    return if left > right { left } else { right };
}

func unused[T](given: T) -> int { return given.lonely; }

func area_of(shape: shapes.Shape, scale: int = 1) -> int {
    total = shapes.area(shape) * scale;
    return total;
}

func main() {
    dog = Dog { name: String.from("a") };
    box = shapes.Box { width: 2, name: String.from("b") };
    print(f"çok 😀 {dog.name} {box.width:>3} {area_of(shapes.Shape.Square(2), scale: 3)}");
    print(dog.shout(), dog.twice(), largest(1, 2));
    pair = Pair { left: 1, right: 2 };
    print(pair.left, pair.first());
    mut count = 0;
    for i in 0..3 { count += i; }
    if count > 0 { count = 1; }
    let shapes.Box { width, name } = box;
    print(count, width, name);
    left = 5;
    small = Pair { left, right: 1 };
    print(small.left);
    match shapes.Shape.Empty { shapes.Shape.Square(side) => { print(side); } shapes.Shape.Empty => {} }
}
''',
    'src/shapes.nili': '''pub struct Box { width: int, name: String }
pub enum Shape { Square(int), Empty }

pub func area(shape: Shape) -> int {
    return match shape { Shape.Square(side) => side * side, Shape.Empty => 0 };
}

func test_area() { assert(area(Shape.Square(3)) == 9); }
''',
    'src/other.nili': 'import shapes;\n\npub func big(shape: shapes.Shape) -> bool { return shapes.area(shape) > 9; }\n',
    'src/apart.nili': 'pub func area(x: int) -> int { return x; }\n\nfunc main() { print(area(1)); }\n',
}
for name, text in files.items():
    (root / name).parent.mkdir(parents=True, exist_ok=True)
    (root / name).write_bytes(text.encode())

p = subprocess.Popen([sys.argv[1], 'lsp'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
number = 0

def send(obj):
    b = json.dumps(obj).encode()
    p.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b)
    p.stdin.flush()

def ask(method, params):
    global number
    number += 1
    send({'jsonrpc': '2.0', 'id': number, 'method': method, 'params': params})
    while True:
        n = 0
        while (line := p.stdout.readline()) not in (b'\r\n', b''):
            assert line.startswith(b'Content-Length: ') and line.endswith(b'\r\n'), line
            n = int(line.split(b':')[1])
        got = json.loads(p.stdout.read(n))
        if got.get('id') == number:
            return got

def units(s):
    return len(s.encode('utf-16-le')) // 2

# line and column of the nth word in a file
def at(name, word, nth=0, text=None):
    text = files[name] if text is None else text
    i = -1
    for _ in range(nth + 1):
        i = text.index(word, i + 1)
    before = text[:i]
    return {'line': before.count('\n'), 'character': units(before.split('\n')[-1])}

def uri(name):
    return (root / name).as_uri()

def open_file(name, text=None):
    send({'jsonrpc': '2.0', 'method': 'textDocument/didOpen',
          'params': {'textDocument': {'uri': uri(name), 'languageId': 'nili', 'version': 1, 'text': files[name] if text is None else text}}})

def where(name, position, **more):
    return {'textDocument': {'uri': uri(name)}, 'position': position, **more}

def by_name(u):
    found = [name for name in files if uri(name).lower() == u.replace('%3A', ':').lower()]
    assert len(found) == 1, u
    return found[0]

def offset(text, position):
    lines = text.split('\n')
    line = lines[position['line']]
    n = 0
    while units(line[:n]) < position['character']:
        n += 1
    return sum(len(l) + 1 for l in lines[:position['line']]) + n

# the project after a rename, or the message that says why not
def renamed(name, word, new, nth=0):
    got = ask('textDocument/rename', where(name, at(name, word, nth), newName=new))
    if 'error' in got:
        return got['error']['message']
    out = {}
    for u, edits in got['result']['changes'].items():
        file = by_name(u)
        text = files[file]
        for e in sorted(edits, key=lambda e: (e['range']['start']['line'], e['range']['start']['character']), reverse=True):
            text = text[:offset(text, e['range']['start'])] + e['newText'] + text[offset(text, e['range']['end']):]
        out[file] = text
    return out

caps = ask('initialize', {'workspaceFolders': [{'uri': root.as_uri(), 'name': 'x'}], 'capabilities': {}})['result']['capabilities']
for what in ['referencesProvider', 'documentHighlightProvider', 'renameProvider', 'documentSymbolProvider', 'signatureHelpProvider']:
    assert caps[what], caps
open_file('src/main.nili')
M, X, O = 'src/main.nili', 'src/shapes.nili', 'src/other.nili'
main, shapes, other = files[M], files[X], files[O]

def check(got, **want):
    want = {k: v for k, v in zip([M, X, O], [want.get('main', main), want.get('shapes', shapes), want.get('other', other)]) if v != files[k]}
    assert got == want, json.dumps(got, indent=1, ensure_ascii=False)

# a function of another file, from either side. apart.nili has one of the same name that is another
want = dict(main=main.replace('shapes.area(', 'shapes.size('), other=other.replace('shapes.area(', 'shapes.size('),
            shapes=shapes.replace('area(shape', 'size(shape').replace('assert(area', 'assert(size'))
check(renamed(M, 'area(shape)', 'size'), **want)
# fields: in f strings, literals and patterns, and not the name of Dog
check(renamed(M, 'width: 2', 'wide'), main=main.replace('width: 2', 'wide: 2').replace('box.width', 'box.wide').replace('{ width, name }', '{ wide: width, name }'),
      shapes=shapes.replace('width', 'wide'))
check(renamed(M, 'name: String }', 'title'), main=main.replace('Dog { name:', 'Dog { title:').replace('self.name', 'self.title').replace('dog.name', 'dog.title'))
# a method of a trait with all of its impls
check(renamed(M, 'shout', 'bark', 3), main=main.replace('shout', 'bark'))
# variants, types, parameters given by name, type parameters, generic fields
check(renamed(M, 'Square', 'Quad'), main=main.replace('Square', 'Quad'), shapes=shapes.replace('Square', 'Quad'))
open_file(X)
check(renamed(X, 'Shape', 'Form'), main=main.replace('.Shape', '.Form'), other=other.replace('.Shape', '.Form'), shapes=shapes.replace('Shape', 'Form'))
check(renamed(M, 'scale: 3', 'by'), main=main.replace('scale', 'by'))
check(renamed(M, 'left: 1', 'low'), main=main.replace('{ left: T', '{ low: T').replace('{ left: 1', '{ low: 1').replace('pair.left', 'pair.low').replace('{ left, right', '{ low: left, right').replace('small.left', 'small.low'))
check(renamed(M, 'left > right', 'low'), main=main.replace('(left: T', '(low: T').replace('if left > right { left }', 'if low > right { low }'))
# locals
check(renamed(M, 'width, name }', 'w'), main=main.replace('{ width, name }', '{ width: w, name }').replace('print(count, width', 'print(count, w'))
check(renamed(M, 'left = 5', 'five'), main=main.replace('left = 5', 'five = 5').replace('{ left, right', '{ left: five, right'))
check(renamed(M, 'count += i', 'sum'), main=main.replace('count', 'sum'))
check(renamed(M, 'dog.name', 'pet'), main=main.replace('dog =', 'pet =').replace('dog.', 'pet.'))

# what it can't do it says, and changes nothing
for word, new, why in [('count += i', 'dog', ''), ('count += i', 'while', "can't be a name"), ('count += i', 'a b', "can't be a name"), ('count += i', '', "can't be a name"),
                       ('print(', 'show', 'comes with the language'), ('json', 'j', ''), ('Dog {', 'Pair', ''), ('area_of', 'largest', ''),
                       ('lonely', 'x', 'nothing is known'), ('total =', 'scale', '')]:
    got = renamed(M, word, new)
    assert isinstance(got, str) and why in got, (word, new, got)

def uses(name, word, nth=0, declared=True):
    got = ask('textDocument/references', where(name, at(name, word, nth), context={'includeDeclaration': declared}))['result']
    return sorted((by_name(g['uri']), g['range']['start']['line']) for g in got)
assert uses(M, 'area(shape)') == [(M, 26), (O, 2), (X, 3), (X, 7)], uses(M, 'area(shape)')
assert len(uses(M, 'area(shape)', declared=False)) == 3
assert len(ask('textDocument/documentHighlight', where(M, at(M, 'count += i')))['result']) == 5
assert ask('textDocument/prepareRename', where(M, at(M, 'count += i')))['result']['start'] == at(M, 'count += i')
assert 'error' in ask('textDocument/prepareRename', where(M, at(M, 'print(')))
# a name in an f string has a hover too, and a jump
assert 'width: int' in ask('textDocument/hover', where(M, at(M, 'box.width')| {'character': at(M, 'box.width')['character'] + 5}))['result']['contents']['value']
jump = ask('textDocument/definition', where(M, at(M, 'area(shape)')))['result']
assert by_name(jump['uri']) == X and jump['range']['start'] == {'line': 3, 'character': 9}, jump

def hint(line):
    text = main.replace('    mut count = 0;\n', '    ' + line.replace('|', '') + '\n    mut count = 0;\n')
    open_file(M, text)
    spot = at(M, '    ' + line.replace('|', '') + '\n    mut count', text=text)
    spot['character'] += 4 + units(line[:line.index('|')])
    got = ask('textDocument/signatureHelp', where(M, spot))['result']
    return got and (got['signatures'][0]['label'].split('(')[0], [q['label'] for q in got['signatures'][0]['parameters']], got['activeParameter'])
area = ('func area_of', ['shape: shapes.Shape', 'scale: int'])
assert hint('area_of(|') == (*area, 0), hint('area_of(|')
assert hint('area_of(shapes.Shape.Empty, |)') == (*area, 1)
assert hint('x = area_of(shapes.Shape.Square(2), |2);') == (*area, 1)
assert hint('print(area_of(|)') == (*area, 0)
assert hint('shapes.area(|)') == ('func area', ['shape: shapes.Shape'], 0)
assert hint('dog.name.replace("a, (", |)')[2] == 1
assert hint('x = [1, |];') is None and hint('area_of(1); |') is None and hint('if count > 1 { |') is None
open_file(M)

outline = ask('textDocument/documentSymbol', {'textDocument': {'uri': uri(M)}})['result']
assert [s['name'] for s in outline] == ['Dog', 'Pair', 'Loud', 'impl Loud for Dog', 'impl Pair', 'largest', 'unused', 'area_of', 'main'], outline
assert [c['name'] for c in outline[2]['children']] == ['shout', 'twice'] and outline[-1]['range']['end']['line'] == main.count('\n') - 1, outline

# completion goes on when an import is not there or a type is wrong
for broken in ['import nothere;\n', 'struct Bad { a: Nope, b: int }\n', 'struct Bad {\n    a: Nope,\n    b: int,\n}\n', 'func bad(a: Nope) {\n    print(1);\n}\n', 'import std.\n']:
    text = broken + main.replace('    mut count = 0;\n', '    dog.\n    mut count = 0;\n')
    open_file(M, text)
    spot = at(M, '    dog.\n', text=text)
    spot['character'] = 8
    got = ask('textDocument/completion', where(M, spot))['result']
    assert {i['label'] for i in got} == {'name', 'shout', 'twice'}, (broken, got)
for line in ['print(f"{dog.', 'print(f"a {dog.name} {dog.']:
    text = main.replace('    mut count = 0;\n', f'    {line}\n    mut count = 0;\n')
    open_file(M, text)
    spot = at(M, line + '\n', text=text)
    spot['character'] += units(line)
    got = ask('textDocument/completion', where(M, spot))['result']
    assert {i['label'] for i in got} == {'name', 'shout', 'twice'}, (line, got)

# without a nili.toml a file in a folder still finds what the program has
# windows keeps it while the other open files are still being checked
for _ in range(100):
    try:
        (root / 'nili.toml').unlink()
        break
    except PermissionError:
        time.sleep(0.1)
(root / 'src/deep').mkdir()
(root / 'src/deep/far.nili').write_text('import shapes;\n\npub func far(b: shapes.Box) -> int { return b.width; }\n')
send({'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {'textDocument': {'uri': uri('src/deep/far.nili'), 'text': (root / 'src/deep/far.nili').read_text()}}})
got = ask('textDocument/hover', where('src/deep/far.nili', {'line': 2, 'character': 48}))['result']
assert got and 'width: int' in got['contents']['value'], got

ask('shutdown', None)
send({'jsonrpc': '2.0', 'method': 'exit'})
assert p.wait(timeout=20) == 0
