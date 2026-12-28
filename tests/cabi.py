#!/usr/bin/env python3
"""random structs between nili and c: as arguments, back from a function, through callbacks and in a c ...
both sides know what has to arrive. usage: tests/cabi.py build/nili [first seed] [how many]"""
import os
import random
import subprocess
import sys
import tempfile

NUMBERS = [("i8", "int8_t"), ("u8", "uint8_t"), ("i16", "int16_t"), ("u16", "uint16_t"), ("i32", "int32_t"),
           ("u32", "uint32_t"), ("int", "int64_t"), ("uint", "uint64_t"), ("f32", "float"), ("float", "double"),
           ("bool", "bool"), ("*u8", "char *"), ("c_long", "long"), ("c_ulong", "unsigned long")]
WIDE = {"i8": "int", "u8": "int", "i16": "int", "u16": "int", "bool": "int", "f32": "double"}

C_START = """#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
static uint64_t value(uint64_t seed, uint64_t step) {
    uint64_t x = ((seed ^ (step >> 32)) & 4294967295u) * 1000003 % 4294967296ull + (step & 4294967295u) * 65537;
    x = x % 1000000007 * 2654435761u;
    return (x ^ (x >> 15)) & 1152921504606846975ull;
}
"""
NILI_START = """
func value(seed: uint, step: uint) -> uint {
    mut x = ((seed ^ (step >> 32)) & 4294967295) * 1000003 % 4294967296 + (step & 4294967295) * 65537;
    x = x % 1000000007 * 2654435761;
    return (x ^ (x >> 15)) & 1152921504606846975;
}

mut bad = 0;

func check(id: int, what: str, ok: bool) {
    if !ok {
        print(f"{what}{id} differs");
        bad += 1;
    }
}
"""


class Number:
    def __init__(self, nili, c):
        self.nili, self.c = nili, c

    def var(self, name):
        return f"{self.c} {name}"

    # one of the type from 60 random bits
    def made(self, bits):
        n = self.nili
        if n == "bool":
            return f"({bits} & 1 == 1)", f"(({bits} & 1) == 1)"
        if n == "*u8":
            return f"ptr_from({bits})", f"(char *)(uintptr_t){bits}"
        if n in ("f32", "float"):
            return f"({n}(int({bits} % 4096)) * 0.25)", f"(({self.c})(int64_t)({bits} % 4096) * ({self.c})0.25)"
        if n in ("int", "uint"):
            return f"{n}({bits})", f"({self.c}){bits}"
        # every bit of the small ones, the top one too
        width = {"8": 255, "6": 65535}.get(n[-1], 4294967295)
        half = 0 if n[0] == "u" or n == "c_ulong" else (width + 1) // 2
        return f"{n}(int({bits} & {width}) - {half})", f"({self.c})((int64_t)({bits} & {width}u) - {half}ll)"

    def mixed(self, h, x):
        n = self.nili
        if n == "bool":
            return f"value({h}, uint(int({x})))", f"value({h}, (uint64_t){x})"
        if n == "*u8":
            return f"value({h}, uint({x}))", f"value({h}, (uint64_t)(uintptr_t){x})"
        if n in ("f32", "float"):
            return f"value({h}, uint(int({x} * 4.0)))", f"value({h}, (uint64_t)(int64_t)({x} * 4))"
        if n in ("uint", "c_ulong") or n[0] == "u":
            return f"value({h}, uint({x}))", f"value({h}, (uint64_t){x})"
        return f"value({h}, uint(int({x}) + 4611686018427387904))", f"value({h}, (uint64_t)((int64_t){x} + 4611686018427387904ll))"

    def leaves(self, place):
        yield self, place


class Array:
    def __init__(self, item, count):
        self.item, self.count, self.nili = item, count, f"[{item.nili}; {count}]"

    def var(self, name):
        return self.item.var(f"{name}[{self.count}]")

    def leaves(self, place):
        for i in range(self.count):
            yield from self.item.leaves(f"{place}[{i}]")


class Struct:
    def __init__(self, id, r, kinds):
        self.id, self.nili, self.c = id, f"S{id}", f"S{id}"
        self.union = r.random() < 0.2
        alike = pick(r, kinds) if r.random() < 0.3 else None
        count = r.randint(1, 9 if r.random() < 0.2 else 4)
        self.fields = [alike or field(r, kinds) for _ in range(count)]
        self.words, self.marks = "", ""
        if self.union:
            self.words = " union"
        mark = r.random()
        if mark < 0.12 and not self.union:
            self.words, self.marks = " packed", " __attribute__((packed))"
        elif mark < 0.25:
            n = r.choice([2, 4, 8, 16, 16])
            self.words, self.marks = f"{self.words} align({n})", f" __attribute__((aligned({n})))"

    def var(self, name):
        return f"{self.c} {name}"

    def made(self, bits):
        return f"make{self.id}({bits})", f"make{self.id}({bits})"

    def mixed(self, h, x):
        return f"mix{self.id}({h}, {x})", f"mix{self.id}({h}, {x})"

    # of a union only the last field is there
    def leaves(self, place):
        for i, f in enumerate(self.fields):
            if not self.union or i == len(self.fields) - 1:
                yield from f.leaves(f"{place}.f{i}")

    def text(self):
        i, name = self.id, self.nili
        fields = "".join(f"    f{n}: {f.nili},\n" for n, f in enumerate(self.fields))
        c_fields = "".join(f"    {f.var(f'f{n}')};\n" for n, f in enumerate(self.fields))
        fill, c_fill, mix, c_mix = "", "", "", ""
        for n, (leaf, place) in enumerate(self.leaves("x")):
            a, b = leaf.made(f"value(seed, {n})")
            fill, c_fill = fill + f"    {place} = {a};\n", c_fill + f"    {place} = {b};\n"
            a, b = leaf.mixed("h", place)
            mix, c_mix = mix + f"    h = {a};\n", c_mix + f"    h = {b};\n"
        nili = f"""struct {name}{self.words} {{
{fields}}}
extern mut zero{i}: {name};
extern func size{i}() -> int;
ikwid func make{i}(seed: uint) -> {name} {{
    mut x = zero{i};
{fill}    return x;
}}
ikwid func mix{i}(seed: uint, x: {name}) -> uint {{
    mut h = seed;
{mix}    return h;
}}
"""
        c = f"""typedef {'union' if self.union else 'struct'} {{
{c_fields}}}{self.marks} {name};
{name} zero{i};
int64_t size{i}(void) {{ return sizeof({name}) * 100 + _Alignof({name}); }}
static {name} make{i}(uint64_t seed) {{
    {name} x;
    memset(&x, 0, sizeof x);
{c_fill}    return x;
}}
static uint64_t mix{i}(uint64_t h, {name} x) {{
{c_mix}    return h;
}}
"""
        return nili, c


# often floats, a few of them alone have rules of their own
def pick(r, kinds):
    if r.random() < 0.35:
        return kinds[r.choice([8, 9])]
    return r.choice(kinds)


def field(r, kinds):
    k = pick(r, kinds)
    return Array(k, 40 if r.random() < 0.1 else r.randint(1, 4)) if r.random() < 0.2 else k


def call(id, r, kinds):
    params = [pick(r, kinds) for _ in range(r.randint(1, 11))]
    ret = pick(r, kinds)
    names = range(len(params))
    seeds = [str(id * 100 + i) for i in names]
    in_n = ", ".join(f"a{i}: {p.nili}" for i, p in enumerate(params))
    in_c = ", ".join(p.var(f"a{i}") for i, p in enumerate(params))
    types_n = ", ".join(p.nili for p in params)
    types_c = ", ".join(p.c for p in params)
    # what a param gets, and a pointer has no type of its own in a let
    given_n = ", ".join(p.made(s)[0] for p, s in zip(params, seeds))
    given_c = ", ".join(p.made(s)[1] for p, s in zip(params, seeds))
    mix_n = "".join(f"    h = {p.mixed('h', f'a{i}')[0]};\n" for i, p in enumerate(params))
    mix_c = "".join(f"    h = {p.mixed('h', f'a{i}')[1]};\n" for i, p in enumerate(params))
    back_n, back_c = ret.made("h")
    same_n = lambda a, b: f"{ret.mixed('1', a)[0]} == {ret.mixed('1', b)[0]}"
    same_c = lambda a, b: f"{ret.mixed('1', a)[1]} == {ret.mixed('1', b)[1]}"
    rest = "".join(f"    {p.var(f'a{i}')} = ({p.c})va_arg(l, {WIDE[p.nili]});\n" if p.nili in WIDE else
                   f"    {p.var(f'a{i}')} = va_arg(l, {p.c});\n" for i, p in enumerate(params))
    lets = "".join(f"    a{i}: {p.nili} = {p.made(s)[0]};\n" for i, (p, s) in enumerate(zip(params, seeds)))
    c = f"""{ret.c} give{id}({in_c}) {{
    uint64_t h = {id};
{mix_c}    return {back_c};
}}
uint64_t rest{id}(int first, ...) {{
    uint64_t h = {id};
    va_list l;
    va_start(l, first);
{rest}    va_end(l);
{mix_c}    return h;
}}
extern {ret.c} take{id}({types_c});
int call{id}({ret.c} (*f)({types_c})) {{
    {ret.c} x = f({given_c});
    {ret.c} y = take{id}({given_c});
    {ret.c} z = give{id}({given_c});
    return {same_c('x', 'z')} && {same_c('y', 'z')};
}}
"""
    nili = f"""extern func give{id}({in_n}) -> {ret.nili};
extern func rest{id}(first: i32, ...) -> uint;
extern func call{id}(f: extern func({types_n}) -> {ret.nili}) -> i32;
extern func take{id}({in_n}) -> {ret.nili} {{
    ikwid {{
    mut h: uint = {id};
{mix_n}    return {back_n};
    }}
}}
ikwid func test{id}() {{
{lets}    x = give{id}({', '.join(f'a{i}' for i in names)});
    y = take{id}({', '.join(f'a{i}' for i in names)});
    f: extern func({types_n}) -> {ret.nili} = give{id};
    z = f({', '.join(f'a{i}' for i in names)});
    check({id}, "give", {same_n('x', 'y')});
    check({id}, "pointer", {same_n('z', 'y')});
    check({id}, "callback", call{id}(take{id}) == 1);
    got = rest{id}(1, {', '.join(f'a{i}' for i in names)});
    mut h: uint = {id};
{mix_n}    check({id}, "rest", got == h);
}}
"""
    return nili, c


def program(seed):
    r = random.Random(seed)
    kinds = [Number(*n) for n in NUMBERS]
    c, nili, main = C_START, NILI_START, ""
    for i in range(12):
        s = Struct(i, r, kinds)
        a, b = s.text()
        nili, c = nili + a, c + b
        kinds.append(s)
        main += f'    check({i}, "size", size{i}() == int(size_of({s.nili}) * 100 + align_of({s.nili})));\n'
    for i in range(25):
        a, b = call(i, r, kinds)
        nili, c = nili + a, c + b
        main += f"    test{i}();\n"
    return nili + f"ikwid func main() -> int {{\n{main}    return min(bad, 1);\n}}\n", c


def main():
    nili = os.path.abspath(sys.argv[1])
    first, count = int(sys.argv[2]) if len(sys.argv) > 2 else 1, int(sys.argv[3]) if len(sys.argv) > 3 else 6
    cc = "clang" if os.name == "nt" or "NT" in os.uname().sysname else "cc"
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        os.chdir(tmp)
        for seed in range(first, first + count):
            text, c = program(seed)
            with open("one.nili", "w") as f:
                f.write(text)
            with open("one.c", "w") as f:
                f.write(c)
            subprocess.run([cc, "-w", "-O1", "-fPIC", "-c", "one.c", "-o", "one.o"], check=True)
            for level in ["-O0", "-O3"]:
                build = subprocess.run([nili, "build", "one.nili", "-o", "one.exe", level, "one.o"], capture_output=True, text=True)
                run = build if build.returncode else subprocess.run([os.path.join(tmp, "one.exe")], capture_output=True, text=True, timeout=60)
                if run.returncode:
                    failed += 1
                    print(f"seed {seed} {level}: exit {run.returncode}\n{(run.stdout + run.stderr)[:1500]}")
                    keep = os.environ.get("KEEP")
                    if keep:
                        for name, body in [("one.nili", text), ("one.c", c)]:
                            with open(os.path.join(keep, name), "w") as f:
                                f.write(body)
        # windows can't delete the directory a program is in
        os.chdir(os.path.dirname(nili))
    print("cabi: all the same" if not failed else f"cabi: {failed} failed")
    return min(failed, 1)


sys.exit(main())
