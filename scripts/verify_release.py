#!/usr/bin/env python3
"""Offline deterministic release packager and verifier for Nili."""
import argparse
import hashlib
import io
import os
import re
import subprocess
import sys
import tarfile
import tempfile


def source_version(repo_root: str) -> str:
    main_path = os.path.join(repo_root, "src", "main.nili")
    with open(main_path, "r", encoding="utf-8") as fh:
        content = fh.read()
    m = re.search(r'^VERSION\s*=\s*"([^"]+)"\s*;', content, re.MULTILINE)
    if not m:
        raise RuntimeError(f"VERSION not found in {main_path}")
    return m.group(1)


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def add_normalized_file(tar: tarfile.TarFile, src_path: str, arcname: str, mode: int) -> None:
    with open(src_path, "rb") as fh:
        data = fh.read()
    info = tarfile.TarInfo(name=arcname)
    info.size = len(data)
    info.mode = mode
    info.uid = 0
    info.gid = 0
    info.uname = ""
    info.gname = ""
    info.mtime = 0
    tar.addfile(info, io.BytesIO(data))


def cmd_package(args: argparse.Namespace) -> int:
    ver = source_version(args.repo)
    os.makedirs(args.out_dir, exist_ok=True)
    stem = f"nili-{ver}-{args.target}"
    tar_name = f"{stem}.tar.gz"
    tar_path = os.path.join(args.out_dir, tar_name)

    entries = [
        (os.path.abspath(args.compiler), f"{stem}/bin/nili", 0o755),
    ]
    for doc in ("README.md", "LICENSE"):
        p = os.path.join(args.repo, doc)
        if os.path.isfile(p):
            entries.append((p, f"{stem}/{doc}", 0o644))
    entries.sort(key=lambda item: item[1])

    import gzip

    with open(tar_path, "wb") as raw_fh:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw_fh, mtime=0) as gz_fh:
            with tarfile.open(fileobj=gz_fh, mode="w", format=tarfile.USTAR_FORMAT) as tar:
                for src, arc, mode in entries:
                    add_normalized_file(tar, src, arc, mode)

    checksums = []
    for name in sorted(os.listdir(args.out_dir)):
        if name.endswith(".tar.gz"):
            full = os.path.join(args.out_dir, name)
            checksums.append(f"{sha256_file(full)}  {name}\n")
    sums_path = os.path.join(args.out_dir, "SHA256SUMS")
    with open(sums_path, "w", encoding="utf-8") as fh:
        fh.writelines(checksums)
    print(f"packaged {tar_name} (version {ver})")
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    src_ver = source_version(args.repo)
    if src_ver != args.version:
        print(f"error: source VERSION ({src_ver}) != expected ({args.version})", file=sys.stderr)
        return 1

    sums_path = os.path.join(args.dir, "SHA256SUMS")
    if not os.path.isfile(sums_path):
        print(f"error: missing SHA256SUMS in {args.dir}", file=sys.stderr)
        return 1

    expected_targets = [t.strip() for t in args.targets.split(",") if t.strip()]
    expected_files = {f"nili-{args.version}-{t}.tar.gz" for t in expected_targets}
    actual_files = {n for n in os.listdir(args.dir) if n.endswith(".tar.gz")}

    missing = sorted(expected_files - actual_files)
    extra = sorted(actual_files - expected_files)
    if missing:
        print(f"error: missing artifacts: {', '.join(missing)}", file=sys.stderr)
        return 1
    if extra:
        print(f"error: unexpected artifacts: {', '.join(extra)}", file=sys.stderr)
        return 1

    recorded = {}
    with open(sums_path, "r", encoding="utf-8") as fh:
        for line in fh:
            stripped = line.strip()
            if not stripped:
                continue
            parts = stripped.split()
            if len(parts) != 2:
                print(f"error: malformed SHA256SUMS line: {stripped}", file=sys.stderr)
                return 1
            digest, fname = parts[0], parts[1].lstrip("*")
            recorded[fname] = digest

    if set(recorded.keys()) != expected_files:
        print("error: SHA256SUMS file list does not match expected artifacts", file=sys.stderr)
        return 1

    for fname in sorted(expected_files):
        full = os.path.join(args.dir, fname)
        actual_digest = sha256_file(full)
        if actual_digest != recorded[fname]:
            print(f"error: checksum mismatch for {fname}", file=sys.stderr)
            return 1
        stem = fname[:-7]
        with tarfile.open(full, "r:gz") as tar:
            names = set(tar.getnames())
        for required in (f"{stem}/bin/nili", f"{stem}/README.md"):
            if required not in names:
                print(f"error: {fname} missing required entry {required}", file=sys.stderr)
                return 1

    if args.smoke_target:
        smoke_tar = os.path.join(args.dir, f"nili-{args.version}-{args.smoke_target}.tar.gz")
        if not os.path.isfile(smoke_tar):
            print(f"error: smoke target tarball not found: {smoke_tar}", file=sys.stderr)
            return 1
        with tempfile.TemporaryDirectory() as tmp:
            with tarfile.open(smoke_tar, "r:gz") as tar:
                tar.extractall(tmp)
            extracted = os.path.join(tmp, f"nili-{args.version}-{args.smoke_target}", "bin", "nili")
            ver_out = subprocess.run([extracted, "--version"], capture_output=True, text=True, timeout=10)
            if ver_out.returncode != 0 or args.version not in ver_out.stdout:
                print(f"error: extracted compiler --version failed: {ver_out.stdout} {ver_out.stderr}", file=sys.stderr)
                return 1
            src = os.path.join(tmp, "smoke.nili")
            exe = os.path.join(tmp, "smoke")
            with open(src, "w", encoding="utf-8") as fh:
                fh.write('func main() { print("release-ok"); }\n')
            build = subprocess.run([extracted, "build", src, "-o", exe], capture_output=True, text=True, timeout=20)
            if build.returncode != 0:
                print(f"error: extracted compiler build failed: {build.stderr}", file=sys.stderr)
                return 1
            run = subprocess.run([exe], capture_output=True, text=True, timeout=10)
            if run.returncode != 0 or run.stdout.strip() != "release-ok":
                print(f"error: smoke run failed: rc={run.returncode} out={run.stdout!r}", file=sys.stderr)
                return 1

    print(f"release verification passed for {args.version} ({', '.join(expected_targets)})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Offline Nili release packager and verifier")
    parser.add_argument("--repo", default=os.getcwd(), help="Repository root")
    sub = parser.add_subparsers(dest="cmd", required=True)

    pkg = sub.add_parser("package", help="Build a deterministic release tarball and SHA256SUMS")
    pkg.add_argument("--compiler", required=True)
    pkg.add_argument("--out-dir", required=True)
    pkg.add_argument("--target", required=True)
    pkg.set_defaults(func=cmd_package)

    ver = sub.add_parser("verify", help="Verify release artifacts offline")
    ver.add_argument("--dir", required=True)
    ver.add_argument("--version", required=True)
    ver.add_argument("--targets", required=True)
    ver.add_argument("--smoke-target", default="")
    ver.set_defaults(func=cmd_verify)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
