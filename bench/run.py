#!/usr/bin/env python3
"""Linux Nili/C/Rust benchmarks. Env: NILI, BENCH_OUT, RUNS."""
import argparse
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time


BENCHES = ('fib', 'sieve', 'sum', 'push', 'strings', 'map', 'sort', 'nbody', 'trees', 'matmul')
ROOT = Path(__file__).resolve().parent.parent


def build(name, build_dir, nili):
    prefix = ROOT / 'bench'
    executables = {lang: build_dir / f'{lang}_{name}' for lang in ('nili', 'c', 'rust')}
    subprocess.run([nili, 'build', prefix / 'nili' / f'{name}.nili', '-o', executables['nili'], '-O2'], check=True)
    subprocess.run(['cc', '-O2', prefix / 'c' / f'{name}.c', '-o', executables['c'], '-lm'], check=True)
    subprocess.run(['rustc', '-C', 'opt-level=2', prefix / 'rust' / f'{name}.rs', '-o', executables['rust']], check=True)
    return executables


def sample(executable, args, stdout, stderr):
    for stream in (stdout, stderr):
        stream.seek(0)
        stream.truncate()
    actions = [(os.POSIX_SPAWN_DUP2, stdout.fileno(), 1), (os.POSIX_SPAWN_DUP2, stderr.fileno(), 2)]
    started = time.perf_counter_ns()
    pid = os.posix_spawn(executable, [executable, *args], os.environ, file_actions=actions)
    _, status, usage = os.wait4(pid, 0)
    elapsed = (time.perf_counter_ns() - started) / 1e6
    code = os.waitstatus_to_exitcode(status)
    if code != 0:
        stderr.seek(0)
        raise RuntimeError(f'{executable.name}: child exit {code}: '
                           f'{stderr.read().decode(errors="replace").strip()}')
    stdout.seek(0)
    return stdout.read(), elapsed, usage.ru_maxrss


def measure(executable, args, runs, want, stdout, stderr):
    times, peaks = [], []
    for i in range(runs + 1):
        got, elapsed, peak = sample(executable, args, stdout, stderr)
        if got != want:
            raise RuntimeError(f'{executable.name}: stdout {got!r} differs from C {want!r}')
        if i:
            times.append(elapsed)
            if peak > 0:
                peaks.append(peak / 1024)
    return statistics.median(times), statistics.median(peaks) if len(peaks) == runs else None


def run(names, build_dir, nili, runs, fib_n):
    print(f'{platform.system()} {platform.machine()}; {runs} measured runs and one warmup per executable')
    for executable, opts in ((nili, '-O2'), ('cc', '-O2 -lm'), ('rustc', '-C opt-level=2')):
        version = subprocess.run([executable, '--version'], capture_output=True, text=True, check=True).stdout
        print(f'{version.splitlines()[0]} [{opts}]')
    print(f'{"bench":8} {"lang":5} {"median ms":>10} {"peak MiB":>10} {"bytes":>10}', flush=True)
    with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
        for name in names:
            executables = build(name, build_dir, nili)
            args = [str(fib_n)] if name == 'fib' else []
            if args:
                print(f'fib n={fib_n}', flush=True)
            want, _, _ = sample(executables['c'], args, stdout, stderr)
            totals = {lang: measure(exe, args, runs, want, stdout, stderr) for lang, exe in executables.items()}
            for lang, exe in executables.items():
                elapsed, peak = totals[lang]
                memory = f'{peak:.2f}' if peak is not None else '-'
                print(f'{name:8} {lang:5} {elapsed:10.3f} {memory:>10} {exe.stat().st_size:10}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='*', metavar='WORKLOAD', help=', '.join(BENCHES))
    parser.add_argument('--fib-n', type=int, default=35, help='Fibonacci input for all languages (0 to 40; default 35)')
    args = parser.parse_args()
    if not 0 <= args.fib_n <= 40:
        parser.error('--fib-n must be between 0 and 40')
    if platform.system() != 'Linux':
        parser.error('per-child wait4 RSS measurements are supported on Linux only')
    bad = sorted(set(args.names) - set(BENCHES))
    if bad:
        parser.error(f'unknown workloads: {", ".join(bad)}')
    try:
        runs = int(os.environ.get('RUNS', '5'))
    except ValueError:
        parser.error('RUNS must be a positive integer')
    if runs <= 0:
        parser.error('RUNS must be a positive integer')
    nili = os.environ.get('NILI', str(ROOT / 'build/nili'))
    if os.path.sep in nili:
        nili = str(Path(nili).resolve())
    output = os.environ.get('BENCH_OUT')
    names = args.names or BENCHES
    try:
        if output:
            directory = Path(output).resolve()
            directory.mkdir(parents=True, exist_ok=True)
            run(names, directory, nili, runs, args.fib_n)
        else:
            with tempfile.TemporaryDirectory(prefix='nili-bench-') as directory:
                run(names, Path(directory), nili, runs, args.fib_n)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
