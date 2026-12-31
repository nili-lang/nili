#!/usr/bin/env python3
# checks the modules, programs and tests of the packages in github.com/nili-lang/packages and builds the programs, but
# runs none of them: python3 tests/listed.py build/nili build/boot/nili
# what the second compiler, an earlier release, cannot do either is not the fault of this one and only gets listed
import os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

LIST = "https://github.com/nili-lang/packages"
new, old = [os.path.abspath(p) for p in sys.argv[1:3]]


def run(*command, cwd=None):
    try:
        p = subprocess.run(command, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        return p.returncode, p.stdout.decode(errors="replace").strip()
    except subprocess.TimeoutExpired:
        return -1, "it takes more than 300 s"


def fetch(url, version, to):
    tag = ["--branch", version] if version else []
    for _ in range(3):
        code, said = run("git", "-c", "core.symlinks=false", "clone", "-q", "--depth", "1", *tag, "--", url, to)
        if code == 0:
            return ""
    return said or "it cannot be fetched"


def jobs(root):
    for where, dirs, files in os.walk(root):
        dirs[:] = [d for d in dirs if not d.startswith(".")]
        for f in files:
            if f.endswith(".nili"):
                path = os.path.join(where, f)
                with open(path, encoding="utf-8") as text:
                    code = text.read()
                starts = re.search(r"^(async )?func main\(", code, re.M)
                # what is further down belongs to a module at the top, which imports it
                if starts or where == root or re.search(r"^func test_", code, re.M):
                    yield ["check", path]
                if starts:
                    yield ["build", path, "-O0"]
                    yield ["build", path, "-O3"]


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
    problem = fetch(LIST, None, os.path.join(home, "list"))
    if problem:
        sys.exit(f"FAIL listed: cannot fetch the list\n{problem}")
    folder = os.path.join(home, "list", "packages")
    work = []
    for f in sorted(os.listdir(folder)):
        # python of ubuntu 22.04 has no tomllib
        with open(os.path.join(folder, f), encoding="utf-8") as text:
            p = dict(re.findall(r'^(\w+) = "(.*)"$', text.read(), re.M))
        name = f.removesuffix(".toml")
        root = os.path.join(home, name)
        problem = fetch(p["url"], p["version"], root)
        if not problem and run("git", "rev-parse", "HEAD", cwd=root)[1] != p["commit"]:
            problem = f"{p['version']} is another commit than the list says"
        if problem:
            print(f"left out: {name}, {problem}")
            continue
        toml = os.path.join(root, "nili.toml")
        # each compiler fetches what the package needs for itself
        needs = os.path.exists(toml) and "[packages]" in open(toml, encoding="utf-8").read()
        if needs:
            shutil.copytree(root, root + ".old")
            code, said = run(new, "get", root)
            before, _ = run(old, "get", root + ".old")
            if code != 0 and before == 0:
                sys.exit(f"FAIL {name}: nili get\n{said}")
        work += [(name, root, job, needs) for job in sorted(jobs(root))]

    def do(at):
        i, (name, root, job, needs) = at
        command = [*job[:2], *(["-o", os.path.join(home, f"out{i}")] if job[0] == "build" else []), *job[2:]]
        code, said = run(new, *command, cwd=root)
        there = root + ".old" if needs else root
        again = [c.replace(root + os.sep, there + os.sep) for c in command]
        how = "works" if code == 0 else "broken" if run(old, *again, cwd=there)[0] == 0 else "as before"
        return how, " ".join([name + ":", "nili", job[0], os.path.relpath(job[1], root), *job[2:]]), said

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(do, enumerate(work)))
    for how, what, said in done:
        if how == "as before":
            print(f"not for the first time, {what}: {next((l for l in said.splitlines() if 'error' in l), said[:200])}")
    for how, what, said in done:
        if how == "broken":
            print(f"FAIL {what}\n{said}")
    good = sum(how == "works" for how, _, _ in done)
    print(f"{good} of {len(done)} work")
    sys.exit(1 if good == 0 or any(how == "broken" for how, _, _ in done) else 0)
