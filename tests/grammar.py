#!/usr/bin/env python3
"""Generate small Nili programs and check the parser, formatter and native output."""
import argparse
from pathlib import Path
import random
import shutil
import subprocess
import tempfile


def expression(rng, values, depth):
    if not depth or rng.randrange(4) == 0:
        if rng.randrange(2):
            name = rng.choice(tuple(values))
            return name, values[name]
        value = rng.randrange(1, 17)
        return str(value), value
    left, a = expression(rng, values, depth - 1)
    right, b = expression(rng, values, depth - 1)
    op = rng.choice('+-*')
    result = a + b if op == '+' else a - b if op == '-' else a * b
    return f'({left} {op} {right})', result


def program(seed, case):
    rng = random.Random((seed << 32) ^ case)
    value = rng.randrange(1, 10)
    step, delta = expression(rng, {'a': value}, 3)
    iterations = rng.randrange(1, 6)
    total = value + iterations * delta
    yes, positive = expression(rng, {'total': total}, 2)
    no, negative = expression(rng, {'total': total}, 2)
    limit = rng.choice((total, total + 1, total - 1))
    payload = rng.randrange(1, 10)
    packed = rng.randrange(2) == 0
    item = f'Value.Packed({payload})' if packed else 'Value.Empty'
    source = f'''enum Value {{ Packed(int), Empty, }}
func id[T](x: T) -> T {{ return x; }}
func score(v: Value) -> int {{
    match v {{
        Value.Packed(x) => {{ return x; }}
        Value.Empty => {{ return 0; }}
    }}
}}
func main() {{
    defer {{ print("done"); }}
    a = {value};
    mut total = a;
    for i in 0..{iterations} {{ total += {step}; }}
    branch = if total >= ({limit}) {{ {yes} }} else {{ {no} }};
    print(id(branch));
    print(score({item}));
}}
'''
    expected = f'{positive if total >= limit else negative}\n{payload if packed else 0}\ndone\n'
    return source, expected.encode()


def checked(argv, *, status=0, stdout=None, diagnostic=None):
    args = list(map(str, argv))
    try:
        result = subprocess.run(args, capture_output=True, timeout=10)
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(f'{args!r}: exceeded {error.timeout}s') from error
    if (result.returncode != status or (stdout is not None and result.stdout != stdout)
            or (diagnostic is not None and diagnostic not in result.stderr)):
        raise RuntimeError(f'{args!r}: exit {result.returncode}; stdout={result.stdout!r}; '
                           f'stderr={result.stderr!r}; expected exit={status}, stdout={stdout!r}, '
                           f'diagnostic={diagnostic!r}')
    return result.stdout


def exercise(nili, directory, source, expected):
    path = directory / 'case.nili'
    bad = directory / 'truncated.nili'
    fmt = directory / 'formatted.nili'
    path.write_text(source, encoding='utf-8')
    bad.write_text(source[:source.rindex('}')], encoding='utf-8')
    checked([nili, '-c', bad], status=1, diagnostic=b'error:')
    for level in ('0', '3'):
        executable = directory / f'case-O{level}'
        checked([nili, 'build', path, '-o', executable, f'-O{level}'])
        checked([executable], stdout=expected)
    fmt.write_text(source, encoding='utf-8')
    checked([nili, 'fmt', fmt])
    first = fmt.read_bytes()
    checked([nili, 'fmt', fmt])
    if fmt.read_bytes() != first:
        raise RuntimeError('formatting changed on the second pass')
    checked([nili, '-c', fmt])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('nili', type=Path)
    parser.add_argument('--seed', type=int, default=1)
    parser.add_argument('--rounds', type=int, default=6)
    opts = parser.parse_args()
    if opts.rounds < 1:
        parser.error('--rounds must be positive')
    nili = opts.nili.resolve()
    directory = Path(tempfile.mkdtemp(prefix='nili-grammar-'))
    for case in range(opts.rounds):
        source, expected = program(opts.seed, case)
        try:
            exercise(nili, directory, source, expected)
        except (OSError, RuntimeError) as error:
            parser.exit(1, f'grammar seed={opts.seed} case={case}: {error}\n'
                           f'fixtures retained in {directory}\n'
                           f'replay: {__file__} {nili} --seed {opts.seed} --rounds {case + 1}\n')
    shutil.rmtree(directory)
    print(f'grammar: {opts.rounds} seed-{opts.seed} cases passed at O0 and O3')


if __name__ == '__main__':
    main()
