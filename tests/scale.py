# a big project must not cost more than its size: checking four times the code takes about four times as long, and a
# small change compiles a few parts again, not the program.  python3 tests/scale.py build/nili
import os, resource, subprocess, sys, tempfile, time

nili = os.path.abspath(sys.argv[1])


# n files that import up to three before them, and a main that calls them all
def project(d, n):
    os.makedirs(f"{d}/src")
    for m in range(n):
        deps = sorted({m * 7 // 11, m // 2, m // 3} - {m})
        s = "".join(f"import src.m{x};\n" for x in deps)
        s += "\n" + "".join(f"STEP_{k} = {m + k};\n" for k in range(8))
        s += f"\npub struct T{m} {{\n    name: String,\n    parts: Vec[int],\n}}\n"
        s += f"\npub func make(n: int) -> T{m} {{\n    mut parts: Vec[int] = Vec.new();\n    for i in 0..n {{\n        parts.push(i * {m + 1});\n    }}\n    return T{m} {{ name: f\"m {{n}}\", parts: parts }};\n}}\n"
        for k in range(8):
            s += f"\npub func f{k}(t: &T{m}, x: int) -> int {{\n    mut sum = x + {k} + STEP_{k};\n    for p in &t.parts {{\n        if p % {k + 2} == 0 {{\n            sum += p;\n        }} else {{\n            sum -= {m % 5 + 1};\n        }}\n    }}\n    return sum;\n}}\n"
        s += "\npub func run(x: int) -> int {\n    t = make(x % 5 + 1);\n    mut all = len(t.name);\n"
        s += "".join(f"    all += f{k}(&t, all % 100);\n" for k in range(8))
        s += "".join(f"    all += m{x}.f1(&m{x}.make(2), 3);\n" for x in deps) + "    return all;\n}\n"
        open(f"{d}/src/m{m}.nili", "w").write(s)
    s = "".join(f"import src.m{m};\n" for m in range(n)) + "\nfunc main() {\n    mut all = 0;\n"
    open(f"{d}/main.nili", "w").write(s + "".join(f"    all += m{m}.run({m});\n" for m in range(n)) + "    print(all);\n}\n")


def nili_in(d, *args):
    start = time.monotonic()
    done = subprocess.run([nili, *args], cwd=d, capture_output=True, text=True)
    if done.returncode != 0:
        sys.exit(f"scale: nili {' '.join(args)} failed\n{done.stdout}{done.stderr}")
    return time.monotonic() - start


with tempfile.TemporaryDirectory() as tmp:
    os.environ["XDG_CACHE_HOME"] = f"{tmp}/cache"
    took = []
    for n in (600, 2400):
        project(f"{tmp}/{n}", n)
        took.append(min(nili_in(f"{tmp}/{n}", "check", "main.nili") for _ in range(4)))
    print(f"scale: 600 files {took[0]:.2f} s, 2400 files {took[1]:.2f} s")
    if took[1] > took[0] * 5.5:
        sys.exit("scale: checking grows faster than the code")
    # up to the ir, where names of globals are looked up once more
    took = [min(nili_in(f"{tmp}/{n}", "-i", "main.nili") for _ in range(2)) for n in (600, 2400)]
    print(f"scale: ir of 600 files {took[0]:.2f} s, of 2400 files {took[1]:.2f} s")
    if took[1] > took[0] * 6:
        sys.exit("scale: lowering grows faster than the code")

    # seconds of all cores, so it says the same on a small machine
    d = f"{tmp}/600"
    path = f"{d}/src/m300.nili"
    text = open(path).read()
    spent = []
    for number in ("5", "55"):
        open(path, "w").write(text.replace("mut sum = x + 5 + ", f"mut sum = x + {number} + "))
        before = resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime
        nili_in(d, "build", "main.nili", "-o", "app")
        spent.append(resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime - before)
    print(f"scale: a build {spent[0]:.1f} s of cpu, after one number changed {spent[1]:.1f} s")
    if spent[1] > spent[0] * 0.24:
        sys.exit("scale: a small change compiles too much again")
print("scale tests passed")
