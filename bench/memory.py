# the most memory a program had at once, in MB, in nili, rust, c++, node and python. checks that they all print
# the same, then takes the median of what hyperfine sees. a language that is not installed is left out.
# usage, from the repo root: python3 bench/memory.py [names...]   env: NILI, BENCH_OUT, RUNS
import json, os, shutil, statistics, subprocess, sys

names = sys.argv[1:] or ['ints', 'texts', 'users', 'map', 'textmap', 'set', 'smallmaps', 'boxes', 'file']
out = os.environ.get('BENCH_OUT', '/tmp/nili-bench')
nili = os.environ.get('NILI', 'build/nili')
runs = os.environ.get('RUNS', '5')
here = 'bench/memory/memory'
os.makedirs(out, exist_ok=True)

text = f'{out}/lines.txt'
with open(text, 'w') as file:
    for i in range(400000):
        file.write(f'line {i} of a file with some words in it, ok\n')

langs = {'nili': f'{out}/memory_nili'}
subprocess.run([nili, 'build', f'{here}.nili', '-o', langs['nili']], check=True)
for lang, tool, build in [('rust', 'rustc', ['-C', 'opt-level=3', f'{here}.rs']),
                          ('c++', 'c++', ['-O2', '-std=c++17', f'{here}.cpp'])]:
    if shutil.which(tool):
        langs[lang] = f'{out}/memory_{tool}'
        subprocess.run([tool, *build, '-o', langs[lang]], check=True)
for lang, tool, end in [('node', 'node', 'js'), ('python', 'python3', 'py')]:
    if shutil.which(tool):
        langs[lang] = f'{tool} {here}.{end}'

def peak(command):
    j = f'{out}/memory.json'
    subprocess.run(['hyperfine', '-N', '-r', runs, '--export-json', j, command], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    r = json.load(open(j))['results'][0]
    # 2.x has a summary, 1.x a list with every run
    seen = ((r.get('summary') or {}).get('memory_peak_resident') or {}).get('median')
    return (seen or statistics.median(r['memory_usage_byte'])) / 2**20

print(f"{'MB':10}" + ''.join(f'{lang:>9}' for lang in langs))
for n in names:
    said = {lang: subprocess.run([*c.split(), n, text], capture_output=True, text=True).stdout for lang, c in langs.items()}
    if len(set(said.values())) != 1:
        sys.exit(f'{n}: they print {said}')
    print(f'{n:10}' + ''.join(f'{peak(f"{c} {n} {text}"):9.1f}' for c in langs.values()), flush=True)
