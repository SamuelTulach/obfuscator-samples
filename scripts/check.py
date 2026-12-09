import argparse
import ctypes
import hashlib
import heapq
import hmac
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

M32 = 0xFFFFFFFF
ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "source" / "samples"
SAMPLES = []


class Result:
    def __init__(self, name, path):
        self.name = name
        self.path = path
        self.checks = 0
        self.failures = []
        self.seconds = 0.0


def sample(exe):
    def register(test):
        SAMPLES.append((exe, test))
        return test
    return register


def run(*args, stdin=None):
    start = time.perf_counter()
    try:
        r = subprocess.run([str(current.path), *args], input=stdin, capture_output=True, timeout=600)
    except subprocess.TimeoutExpired:
        return -1, "timeout"
    finally:
        current.seconds += time.perf_counter() - start
    return r.returncode, r.stdout.decode(errors="replace").replace("\r\n", "\n")


def shorten(value, limit=60):
    text = repr(value)
    return text if len(text) <= limit else text[:limit - 3] + "..."


def difference(got, want):
    if isinstance(got, tuple) and isinstance(want, tuple) and len(got) == len(want) == 2:
        if got[0] != want[0]:
            return f"exit code {got[0]}, expected {want[0]}"
        got, want = got[1], want[1]
    if isinstance(got, str) and isinstance(want, str):
        got, want = got.splitlines(), want.splitlines()
    if isinstance(got, list) and isinstance(want, list):
        for i in range(max(len(got), len(want))):
            g = got[i] if i < len(got) else None
            w = want[i] if i < len(want) else None
            if g != w:
                return f"line {i + 1}: {shorten(g)}, expected {shorten(w)}"
    return f"{shorten(got)}, expected {shorten(want)}"


def pretty(value):
    if isinstance(value, tuple) and len(value) == 2 and isinstance(value[1], (str, list)):
        lines = value[1].splitlines() if isinstance(value[1], str) else value[1]
        return [f"exit code {value[0]}", *lines]
    return [repr(value)]


def check(name, got, want, context=None):
    current.checks += 1
    if got == want:
        return
    if context is None:
        detail = ["got:", *("  " + line for line in pretty(got)), "want:", *("  " + line for line in pretty(want))]
        current.failures.append((name, difference(got, want), detail))
    else:
        current.failures.append((name, "unexpected output", context.splitlines()))


def rotl(v, s):
    s &= 31
    return ((v << s) | (v >> ((32 - s) & 31))) & M32


def xorshift(state):
    state ^= (state << 13) & M32
    state ^= state >> 17
    state ^= (state << 5) & M32
    return state


def seed_state(seed):
    return (seed * 2654435761 + 0x6D2B79F5) & M32 or 1


def is_prime(x):
    return x >= 2 and all(x % d for d in range(2, math.isqrt(x) + 1))


def fnv1a(data):
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & M32
    return h


@sample("00-hello_world")
def test_hello_world():
    check("output", run(), (0, "Hello World!\n"))


@sample("01-arithmetic")
def test_arithmetic():
    def arithmetic(a, b):
        x = a
        for _ in range(8):
            x = xorshift(x)
            x = (x + b) & M32
        rows = [("a       ", a), ("b       ", b), ("a + b   ", a + b), ("a - b   ", a - b),
                ("a * b   ", a * b), ("a ^ b   ", a ^ b), ("a & b   ", a & b), ("a | b   ", a | b),
                ("~a      ", ~a), ("-a      ", -a), ("a << b  ", a << (b & 31)), ("a >> b  ", a >> (b & 31)),
                ("mixed   ", ((a + b) ^ (a * 3)) + ((b << 5) | (a >> 3)) - (a & b)), ("xorshift", x)]
        return "".join(f"{k} = {v & M32} (0x{v & M32:08X})\n" for k, v in rows)

    for a, b in ((1234, 5), (0, 0), (0xFFFFFFFF, 31), (0xDEADBEEF, 0x12345678)):
        check(f"{a},{b}", run(str(a), str(b)), (0, arithmetic(a, b)))


@sample("02-constants")
def test_constants():
    def constants(x):
        s = rotl((((x ^ 0xA5A5A5A5) * 0x9E3779B9) + 0x7F4A7C15) & M32, 13) ^ 0xC0FFEE00
        h = x ^ 0x9E3779B97F4A7C15
        for k in (0xFF51AFD7ED558CCD, 0xC4CEB9FE1A85EC53):
            h = ((h ^ (h >> 33)) * k) & 0xFFFFFFFFFFFFFFFF
        h ^= h >> 33
        table = [0x243F6A88, 0x85A308D3, 0x13198A2E, 0x03707344, 0xA4093822, 0x299F31D0, 0x082EFA98, 0xEC4E6C89,
                 0x452821E6, 0x38D01377, 0xBE5466CF, 0x34E90C6C, 0xC0AC29B7, 0xC97C50DD, 0x3F84D5B5, 0xB5470917]
        flags = [("is_magic", x == 0xDEADBEEF), ("is_in_range", 0x1000 <= x <= 0x7FFF),
                 ("check_key", x ^ 0x5A5A5A5A == 0x1234ABCD)]
        values = [("classify", {42: 1, 0x1337: 2, 0x8BADF00D: 3, 0xCAFEBABE: 4}.get(x, 0), 8), ("scramble", s, 8),
                  ("mix64", h, 16), ("crc32", zlib.crc32(x.to_bytes(4, "little")), 8), ("table_lookup", table[x & 15], 8)]
        out = f"{'x':<13} = {x} (0x{x:08X})\n"
        out += "".join(f"{k:<13} = {'yes' if v else 'no'}\n" for k, v in flags)
        return out + "".join(f"{k:<13} = {v} (0x{v:0{d}X})\n" for k, v, d in values)

    for x in (0, 42, 0x1000, 0x1337, 0x7FFF, 0x8000, 0x1234ABCD ^ 0x5A5A5A5A,
              0x8BADF00D, 0xCAFEBABE, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"x={x}", run(str(x)), (0, constants(x)))
    check("usage", run()[0], 1)


@sample("03-strings")
def test_strings():
    colors = ["red", "green", "blue", "yellow"]
    planets = ["Mercury", "Venus", "Earth", "Mars"]
    for password in ("s3cr3t_p4ss", "wrong", "x", "s3cr3t_p4ss!"):
        want = ("narrow: The quick brown fox jumps over the lazy dog\n"
                "wide: Pack my box with five dozen liquor jugs\n"
                "wide non-ASCII: caf\u00e9, \u00fcber, na\u00efve\n"
                f"password: {'accepted' if password == 's3cr3t_p4ss' else 'rejected'}\n"
                f"color: {colors[len(password) % 4]}\nplanet: {planets[len(password) % 4]}\n"
                f'fnv1a("kernel32.dll") = 0x{fnv1a(b"kernel32.dll"):08X}\n'
                f'fnv1a_w(L"ntdll.dll") = 0x{fnv1a(b"ntdll.dll"):08X}\n'
                "resolve GetTickCount: found\nstack: decrypted on use\n")
        check(f"{password}", run(password), (0, want))
    check("usage", run()[0], 1)


@sample("04-if_else")
def test_if_else():
    def if_else(x):
        mag = ("zero" if x == 0 else "one digit" if x < 10 else "two digits" if x < 100 else "three digits" if x < 1000
               else "thousands" if x < 10**6 else "millions" if x < 10**9 else "billions")
        s = x - (1 << 32) if x >= 1 << 31 else x
        sign = "negative" if s < 0 else "positive" if s > 0 else "zero"
        score = x % 101
        grade = "A" if score >= 90 else "B" if score >= 80 else "C" if score >= 70 else "D" if score >= 60 else "F"
        c = x & 0x7F
        cls = ("control" if c < 0x20 or c == 0x7F else "space" if c == 0x20 else "digit" if 0x30 <= c <= 0x39 else
               "uppercase" if 0x41 <= c <= 0x5A else "lowercase" if 0x61 <= c <= 0x7A else "punctuation")
        if x & 1:
            par = "odd, multiple of 7" if x % 7 == 0 else "odd, 4k+1" if x & 3 == 1 else "odd, 4k+3"
        else:
            par = "even, power of two" if x != 0 and x & (x - 1) == 0 else "even"
        return (f"magnitude: {mag}\nsign:      {sign}\ngrade:     {score} -> {grade}\n"
                f"char:      0x{c:02X} -> {cls}\nparity:    {par}\n")

    for x in (0, 2, 7, 15, 21, 32, 48, 64, 65, 97, 127, 250, 1000, 4294967291, 0x80000000, 1000000007):
        check(f"x={x}", run(str(x)), (0, if_else(x)))


@sample("05-loops")
def test_loops():
    def fizzbuzz(i):
        return "FizzBuzz" if i % 15 == 0 else "Fizz" if i % 3 == 0 else "Buzz" if i % 5 == 0 else str(i)

    def loops(n):
        v, steps = n, 0
        while v != 1:
            v = 3 * v + 1 if v & 1 else v // 2
            steps += 1
        pl = min(n, 100)
        values = [
            ("sum_primes", sum(p for p in range(2, n + 1) if is_prime(p))),
            ("collatz_steps", steps),
            ("digit_sum", sum(map(int, str(n)))),
            ("popcount", bin(n).count("1")),
            ("sum_of_squares", sum(i * i for i in range(1, n + 1))),
            ("count_pairs", sum(1 for a in range(1, pl + 1) for b in range(a, pl + 1) if (a + b) % 7 == 0)),
        ]
        out = "fizzbuzz:       " + " ".join(fizzbuzz(i) for i in range(1, min(n, 15) + 1)) + "\n"
        return out + "".join(f"{k + ':':<16}{v}\n" for k, v in values)

    for n in (1, 7, 15, 27, 100, 9999, 100000):
        check(f"n={n}", run(str(n)), (0, loops(n)))
    for bad in ("0", "100001"):
        check(f"usage {bad}", run(bad)[0], 1)


@sample("06-switch")
def test_switch():
    days = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
    month_days = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
    ops = [
        ("rotl   ", lambda a, b: rotl(a, b)),
        ("rotr   ", lambda a, b: rotl(a, 32 - b)),
        ("bswap  ", lambda a, b: int.from_bytes(a.to_bytes(4, "little"), "big")),
        ("min    ", min),
        ("max    ", max),
        ("absdiff", lambda a, b: abs(a - b)),
        ("avg    ", lambda a, b: (a + b) // 2),
        ("mulhi  ", lambda a, b: (a * b) >> 32),
        ("div    ", lambda a, b: a // b),
        ("mod    ", lambda a, b: a % b),
    ]

    def switch(x):
        day, month, leap, b = x % 7, x % 12 + 1, x % 4 == 0, x % 13 + 1
        md = 29 if month == 2 and leap else month_days[month - 1]
        out = f"day:   {day} -> {days[day]}\n"
        out += f"month: {month}{' (leap year) -> ' if leap else ' -> '}{md} days\nb:     {b}\n"
        return out + "".join(f"{name}(x, b) = {f(x, b) & M32}\n" for name, f in ops)

    for x in (0, 1, 13, 25, 100, 1000003, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"x={x}", run(str(x)), (0, switch(x)))


@sample("07-recursion")
def test_recursion():
    def recursion(n):
        fib = [0, 1]
        while len(fib) <= n:
            fib.append(fib[-1] + fib[-2])
        return (f"factorial({n}) = {math.factorial(n)}\nfibonacci({n}) = {fib[n]}\n"
                f"ackermann(2, {n}) = {2 * n + 3}\nackermann(3, {n % 8}) = {2 ** (n % 8 + 3) - 3}\n"
                f"is_even({n}) = {int(n % 2 == 0)}\nis_odd({n}) = {int(n % 2 == 1)}\n"
                f"power(3, {n}) = {3 ** n}\nhanoi({n % 16}) = {2 ** (n % 16) - 1}\n")

    for n in range(21):
        check(f"n={n}", run(str(n)), (0, recursion(n)))
    check("usage", run("21")[0], 1)


@sample("08-crackme")
def test_crackme():
    def mix(v, rounds):
        if rounds == 0:
            return v
        return mix((rotl(v ^ 0xA5A5A5A5, 7) * 0x2545F491) & M32, rounds - 1) ^ rounds

    def keygen(name):
        h = 0x1337C0DE
        for c in name.encode():
            h = ((h ^ c) * 0x01000193) & M32
            h = (rotl(h, 5) + c * 0x9E37) & M32
        e0, e1 = h >> 16, h & 0xFFFF
        e2 = (mix(h, len(name) % 5 + 3) >> 8) & 0xFFFF
        e3 = [e0 + e1 + e2, e0 ^ e1 ^ e2, e0 * 3 + e1 * 5 + e2 * 7, (e0 | e1) - e2][h & 3] & 0xFFFF
        return f"{e0:04X}-{e1:04X}-{e2:04X}-{e3:04X}"

    good = (0, "License valid. Access granted.\n")
    bad = (2, "Invalid license.\n")
    for name in ("alice", "Bob1", "reverse engineer", "x" * 32, "test", "user", "admin", "guest", "crackme"):
        serial = keygen(name)
        check(f"{name}", run(name, serial), good)
        check(f"{name} lowercase", run(name, serial.lower()), good)
        for i in (0, 5, 10, 18):
            wrong = serial[:i] + ("1" if serial[i] == "0" else "0") + serial[i + 1:]
            check(f"{name} digit {i}", run(name, wrong), bad)
        check(f"{name} separator", run(name, serial.replace("-", "_", 1)), bad)
    check("short name", run("abc", keygen("abc")), bad)
    check("long name", run("x" * 33, keygen("x" * 33)), bad)
    check("usage", run("alice")[0], 1)


@sample("09-function_pointers")
def test_function_pointers():
    ops = [
        ("rotate", lambda a, b: rotl(a, b)),
        ("blend ", lambda a, b: (a & 0xFFFF0000) | (b & 0xFFFF)),
        ("scale ", lambda a, b: (a * 2654435761 + b) & M32),
        ("fold  ", lambda a, b: ((a ^ (a >> 16)) + (b ^ ((b << 16) & M32))) & M32),
    ]

    def function_pointers(x):
        values = [x ^ ((i * 0x9E3779B9) & M32) for i in range(6)]
        name, f = ops[x % 4]
        r = x
        for v in values:
            r = f(r, v)
        odd, visits = 0, [0, 0]
        for i in range(32):
            visits[odd] += 1
            odd ^= (x >> i) & 1
        return ("table:\n" + "".join(f"  {n}(x, 7) = 0x{f(x, 7):08X}\n" for n, f in ops)
                + f"selected: {name}\nreduce:   0x{r:08X}\n"
                + f"sum:      {sum(values)}\nmax:      0x{max(values):08X}\n"
                + f"parity:   {'odd' if odd else 'even'} (even state {visits[0]}, odd state {visits[1]})\n"
                + "lstrlenA: 16\n")

    for x in (0, 1, 2, 3, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"x={x}", run(str(x)), (0, function_pointers(x)))


@sample("10-structs")
def test_structs():
    syllables = ["ka", "lo", "mi", "ra", "ze", "to", "vin", "sa", "dor", "el", "qu", "ny", "bas", "fi", "go", "tha"]

    def structs(seed):
        state = seed

        def next_value():
            nonlocal state
            state = (state * 1664525 + 1013904223) & M32
            return state >> 8

        records = []
        for i in range(10):
            name = (syllables[next_value() & 15] + syllables[next_value() & 15])[:11]
            q = [next_value() % 201 - 50 for _ in range(4)]
            records.append(dict(id=1000 + ((i * 37 + seed) & M32) % 64, name=name.capitalize(), q=q, score=sum(q),
                                age=18 + next_value() % 50, level=1 + next_value() % 5, flags=next_value() & 0xFF))

        def table(title, rs):
            return f"{title}:\n" + "".join(
                f"  {r['id']}  {r['name']:<12}{r['score']}\t[{' '.join(map(str, r['q']))}]"
                f"\tage {r['age']} level {r['level']} flags 0x{r['flags']:02X}\n" for r in rs)

        out = table("generated", records)
        records.sort(key=lambda r: (-r["score"], r["id"]))
        out += table("by score", records)
        records.sort(key=lambda r: (r["name"].encode(), r["id"]))
        out += table("by name", records)
        records.sort(key=lambda r: (r["age"], -r["level"], r["id"]))
        out += table("by age, then level", records)
        out += "ids: " + " ".join(str(r["id"]) for r in sorted(records, key=lambda r: r["id"])) + "\n"
        key = records[seed % 10]["id"]
        out += f"search {key}: {next(r['name'] for r in records if r['id'] == key)}\nsearch 999: not found\n"
        return out + "quarter totals: " + " ".join(str(sum(r["q"][k] for r in records)) for k in range(4)) + "\n"

    for s in (0, 1, 42, 1000, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"seed={s}", run(str(s)), (0, structs(s)))


@sample("11-float_simd")
def test_float_simd():
    def f32(v):
        return struct.unpack("<f", struct.pack("<f", v))[0]

    def fixed(v, d):
        sign = ""
        if v < 0:
            sign, v = "-", -v
        if v >= 1e12:
            return sign + "overflow"
        scale = 10 ** d
        total = int(v * float(scale) + 0.5)
        return sign + str(total // scale) + ("." + str(total % scale).zfill(d) if d > 0 else "")

    def float_simd(seed):
        a = [f32((((seed >> ((i * 2) % 32)) & 0x3F) - 16) / 16.0) for i in range(16)]
        b = [f32((((i * 7 + (seed & 0xFF)) % 61) - 30) / 8.0) for i in range(16)]
        out = "matmul (float):\n"
        for r in range(4):
            row = []
            for c in range(4):
                acc = f32(a[r * 4] * b[c])
                for k in range(1, 4):
                    acc = f32(acc + f32(a[r * 4 + k] * b[k * 4 + c]))
                row.append(fixed(acc, 4))
            out += "  " + " ".join(row) + "\n"
        out += "sse matches scalar: yes\navx matches scalar: yes\n"
        trace = 0.0
        for r in range(4):
            acc = a[r * 4] * b[r]
            for k in range(1, 4):
                acc += a[r * 4 + k] * b[k * 4 + r]
            trace += acc
        out += f"double trace: {fixed(trace, 6)}\n"
        p = [f32(a[i] * a[4 + i]) for i in range(4)]
        out += f"dot_sse(row 0, row 1): {fixed(f32(f32(p[0] + p[2]) + f32(p[1] + p[3])), 6)}\n"
        value = seed / 1000.0 + 2.0
        x = max(value, 1.0)
        for _ in range(20):
            x = 0.5 * (x + value / x)
        out += f"sqrt({fixed(value, 3)}): newton {fixed(x, 6)}, sqrtsd {fixed(math.sqrt(value), 6)}\n"
        t = (seed % 629) / 100.0 - 3.14
        t2 = t * t
        r = -1.0 / 39916800.0
        for c in (1.0 / 362880.0, -1.0 / 5040.0, 1.0 / 120.0, -1.0 / 6.0, 1.0):
            r = r * t2 + c
        out += f"sin_taylor({fixed(t, 2)}) = {fixed(r * t, 6)}\n"
        f = f32((seed % 2001 - 1000) / 8.0)
        out += f"convert {fixed(f, 3)}: truncate {int(f)}, round {round(f)}\n"
        state, total = seed, 0
        for _ in range(16):
            state = (state * 1103515245 + 12345) & M32
            total += (state >> 16) & 0xFF
        return out + f"byte_sum_sse2: {total}\nclassify: nan infinity subnormal zero normal\n"

    for s in (0, 1, 42, 0xC0FFEE, 123456, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"seed={s}", run(str(s)), (0, float_simd(s)))


@sample("12-big_function")
def test_big_function():
    source = (SOURCE / "12-big_function" / "big_function.c").read_text()
    body = source.split("uint32_t out[8])")[1].split("out[0]")[0]
    statements = []
    for line in re.findall(r"^\s*(?:uint32_t )?(v\d = .+);$", body, re.M):
        line = re.sub(r"\(uint(?:32|64)_t\)", "", line)
        name, expr = re.sub(r"\b(0x[0-9A-Fa-f]+|\d+)u\b", r"\1", line).split(" = ", 1)
        statements.append((name, compile(expr, name, "eval")))

    for x, y in ((1234, 5678), (0, 0), (0xFFFFFFFF, 1), (0xDEADBEEF, 0xCAFEBABE)):
        env = {"x": x, "y": y}
        for name, expr in statements:
            env[name] = eval(expr, {}, env) & M32
        values = [env[f"v{i}"] for i in range(8)]
        combined = 0
        for v in values:
            combined ^= v
        want = "".join(f"v{i} = 0x{v:08X}\n" for i, v in enumerate(values)) + f"combined = 0x{combined:08X}\n"
        check(f"{x},{y}", run(str(x), str(y)), (0, want))


@sample("13-tls")
def test_tls():
    def tls(x):
        out = ("callback before entry: yes\nprocess attach count:  1\n"
               "main tls_value:        0x00001234\nmain tls_attached:     1\n")
        for i in range(4):
            v = 0x1234
            for j in range(i + 1):
                v = (v * 31 + x + j) & M32
            out += f"worker {i}: initial 0x00001234 zero 0 attached 1 result 0x{v ^ i:08X}\n"
        return out + ("worker detach count:   4\nmain tls_value after:  0x00001234\n"
                      f"config counter:        {(100 + x) & M32}\nslot sum:              {x}\n"
                      "next_id:               500 501 502\n")

    for x in (0, 77, 0xDEADBEEF, 0xFFFFFFFF):
        for _ in range(5):
            check(f"x={x}", run(str(x)), (0, tls(x)))


@sample("14-imports")
def test_imports():
    def imports(x):
        content = "".join("Line %u: x=%u, x*i=0x%08X\r\n" % (i, x, (x * i) & M32) for i in range(8)).encode()
        return (f"first line: Line 0: x={x}, x*i=0x00000000\n"
                f"file round trip: ok, {len(content)} bytes, extension .tmp\n"
                "registry OS: Windows_NT\n"
                f"RtlComputeCrc32: 0x{zlib.crc32(content):08X}\n"
                "CharUpperA: IMPORT TABLE\nCharLowerA (dynamic): import table\n")

    for x in (0, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"x={x}", run(str(x)), (0, imports(x)))


@sample("15-seh")
def test_seh():
    def seh(x):
        return ("access violation:   0xC0000005\n"
                f"  operation write, address 0x{0x10 + (x & 0xF0):016X}\n"
                "divide by zero:     0xC0000094\n  result unchanged: yes\n"
                f"nested handlers:    handled by outer, argument 0x{x ^ M32:08X}, finally blocks 5\n"
                "continue execution: 3 of 3 resumed, filter calls 3\n"
                f"finally and leave:  steps {11 if x & 1 else 12}, abnormal 0\n")

    for x in (0, 7, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"x={x}", run(str(x)), (0, seh(x)))
    check("usage", run("x")[0], 1)


@sample("16-cpp_classes")
def test_cpp_classes():
    def cpp_classes(seed):
        out = "shapes:\n"
        total = 0.0
        rectangles = named = 0
        for i in range(6):
            kind = ((seed + i) & M32) % 5
            s = float(1 + ((seed >> i) & 7))
            if kind == 0:
                name, cls, area, perimeter = "circle", "class Circle", math.pi * s * s, 2.0 * math.pi * s
            elif kind in (1, 2):
                w, h = (s, s + 2.0) if kind == 1 else (s, s)
                name, cls = ("rectangle", "class Rectangle") if kind == 1 else ("square", "class Square")
                area, perimeter = w * h, 2.0 * (w + h)
                rectangles += 1
            elif kind == 3:
                a, b, c = s + 2.0, s + 3.0, s + 4.0
                p = (a + b + c) / 2.0
                name, cls, area, perimeter = "shape", "class Triangle", (p * (p - a) * (p - b) * (p - c)) ** 0.5, a + b + c
            else:
                name, cls, area, perimeter = "label", "class Label", 9.0, 20.0
                named += 1
            out += "  #%u %s (%s) area %.4f perimeter %.4f\n" % (i, name, cls, area, perimeter)
            total += 36.0 if kind == 4 else area
        return out + ("rectangles (dynamic_cast): %d\nnamed (cross cast):        %d\n" % (rectangles, named)
                      + "total area after scale:    %.4f\n" % total
                      + "diamond: value 36, extra 51, type struct Diamond\n"
                      + "live before delete: 6, after: 0, destroyed: 6\n")

    for s in (0, 1, 2, 3, 4, 0x12345, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"seed={s}", run(str(s)), (0, cpp_classes(s)))
    check("usage", run("x")[0], 1)


@sample("17-cpp_stl")
def test_cpp_stl():
    words = ("alpha", "beta", "gamma", "delta", "beta", "alpha", "omega")

    def cpp_stl(seed):
        values, state = [], seed
        for _ in range(12):
            state = (state * 1664525 + 1013904223) & M32
            values.append((state >> 16) % 100)
        counts = {}
        for v in values:
            counts[words[v % 7]] = counts.get(words[v % 7], 0) + 1
        total, big = sum(values), max(values)
        text = f"sample-{seed % 1000}-text"
        index = 10 + seed % 4
        return ("values:   " + " ".join(map(str, values)) + "\n"
                + "unique:   " + " ".join(map(str, sorted(set(values)))) + "\n"
                + f"sum {total}, even {sum(v % 2 == 0 for v in values)}, max {big} at {values.index(big)}\n"
                + "counts:  " + "".join(f" {w}={counts[w]}" for w in sorted(counts)) + "\n"
                + f"string:   {text.upper()}, find '-' at 6, substr sam\n"
                + f"pipeline: {(((seed + seed % 17) * 3) & M32) ^ total}\n"
                + f"shared_ptr: use_count 2 -> 1, unique_ptr size {len(text)}, weak expired yes\n"
                + f'parse "{seed % 10000}": {seed % 10000}\n'
                + "parse \"12x4\": error bad character 'x' at 2 (position 2)\n"
                + "guard log: +outer +inner -inner -outer +outer +inner -inner rethrow -outer\n"
                + f"at({index}): {values[index] if index < 12 else 'out_of_range'}\n"
                + "catch (...): caught\n")

    for s in (0, 1, 2, 3, 0x12345, 0xDEADBEEF, 0xFFFFFFFF):
        check(f"seed={s}", run(str(s)), (0, cpp_stl(s)))
    check("usage", run("x")[0], 1)


@sample("18-threads")
def test_threads():
    def threads(n):
        tri = n * (n + 1) // 2
        histogram = " ".join(str(4 * sum(1 for i in range(1, n + 1) if i % 8 == b)) for b in range(8))
        return (f"interlocked count: {4 * n}\ninterlocked sum:   {4 * tri}\n"
                f"srw sum:           {4 * tri}\nsrw max:           {n}\n"
                f"histogram:         {histogram}\n"
                f"spinlock sum:      {4 * n * (n + 1) * (2 * n + 1) // 6}\n"
                "barrier saw all:   4\n"
                f"queue items:       {2 * n}\nqueue sum:         {2 * tri}\n")

    for n in (1, 2, 7, 1000, 100000):
        for _ in range(3):
            check(f"n={n}", run(str(n)), (0, threads(n)))
    for bad in ("0", "100001"):
        check(f"usage {bad}", run(bad)[0], 1)


@sample("19-hashes")
def test_hashes():
    def crc32c(data):
        c = M32
        for b in data:
            c ^= b
            for _ in range(8):
                c = (c >> 1) ^ (0x82F63B78 if c & 1 else 0)
        return c ^ M32

    tests = ("crc32 check value:     ", "crc32c check value:    ", "crc32c hardware match: ",
             'sha256("abc"):         ', "sha256(1000000 x 'a'): ", "hmac-sha256 (RFC 4231):")
    for text in ("hello world", "", "abc", "x" * 55, "y" * 56, "z" * 64, "The quick brown fox " * 10):
        t = text.encode()
        want = (f'input:       "{text}" ({len(t)} bytes)\n'
                f"crc32:       0x{zlib.crc32(t):08X}\ncrc32c:      0x{crc32c(t):08X}\n"
                f"sha256:      {hashlib.sha256(t).hexdigest()}\n"
                f"hmac-sha256: {hmac.new(b'brunettes-are-better', t, 'sha256').hexdigest()}\n"
                + "".join(f"test {label} ok\n" for label in tests))
        check(f"{text[:12]!r}", run(text), (0, want))


def gmul(a, b):
    r = 0
    while b:
        if b & 1:
            r ^= a
        a = ((a << 1) ^ (0x1B if a & 0x80 else 0)) & 0xFF
        b >>= 1
    return r


def aes_sbox():
    sbox = []
    for a in range(256):
        inverse = next((b for b in range(1, 256) if gmul(a, b) == 1), 0)
        s = inverse
        for i in range(1, 5):
            s ^= ((inverse << i) | (inverse >> (8 - i))) & 0xFF
        sbox.append(s ^ 0x63)
    return sbox


def aes128_encrypt(sbox, key, block):
    w = [list(key[i:i + 4]) for i in range(0, 16, 4)]
    rcon = 1
    for i in range(4, 44):
        t = w[i - 1]
        if i % 4 == 0:
            t = [sbox[b] for b in t[1:] + t[:1]]
            t[0] ^= rcon
            rcon = gmul(rcon, 2)
        w.append([a ^ b for a, b in zip(w[i - 4], t)])
    s = [a ^ b for a, b in zip(block, sum(w[:4], []))]
    for r in range(1, 11):
        s = [sbox[s[(i + 4 * (i % 4)) % 16]] for i in range(16)]
        if r != 10:
            s = [gmul(s[c * 4], [2, 3, 1, 1][(-row) % 4]) ^ gmul(s[c * 4 + 1], [2, 3, 1, 1][(1 - row) % 4])
                 ^ gmul(s[c * 4 + 2], [2, 3, 1, 1][(2 - row) % 4]) ^ gmul(s[c * 4 + 3], [2, 3, 1, 1][(3 - row) % 4])
                 for c in range(4) for row in range(4)]
        s = [a ^ b for a, b in zip(s, sum(w[r * 4:r * 4 + 4], []))]
    return bytes(s)


def chacha20(key, counter, nonce, data):
    out = b""
    for offset in range(0, len(data), 64):
        state = [0x61707865, 0x3320646E, 0x79622D32, 0x6B206574, *struct.unpack("<8I", key),
                 counter + offset // 64, *struct.unpack("<3I", nonce)]
        x = state[:]
        for _ in range(10):
            for a, b, c, d in ((0, 4, 8, 12), (1, 5, 9, 13), (2, 6, 10, 14), (3, 7, 11, 15),
                               (0, 5, 10, 15), (1, 6, 11, 12), (2, 7, 8, 13), (3, 4, 9, 14)):
                for p, q, r, s in ((a, b, d, 16), (c, d, b, 12), (a, b, d, 8), (c, d, b, 7)):
                    x[p] = (x[p] + x[q]) & M32
                    x[r] = rotl(x[r] ^ x[p], s)
        stream = struct.pack("<16I", *[(u + v) & M32 for u, v in zip(x, state)])
        out += bytes(u ^ v for u, v in zip(data[offset:offset + 64], stream))
    return out


@sample("20-cipher")
def test_cipher():
    sbox = aes_sbox()
    message = b"The quick brown fox jumps over the lazy dog."
    for seed in (0, 1, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        state, stream = seed_state(seed), b""
        while len(stream) < 76:
            state = xorshift(state)
            stream += struct.pack("<I", state)
        key, iv, chacha_key, nonce = stream[:16], stream[16:32], stream[32:64], stream[64:76]
        padded = message + bytes([16 - len(message) % 16]) * (16 - len(message) % 16)
        cbc, block = b"", iv
        for i in range(0, len(padded), 16):
            block = aes128_encrypt(sbox, key, bytes(a ^ b for a, b in zip(padded[i:i + 16], block)))
            cbc += block
        want = (f"aes-128 key:      {key.hex()}\naes-128-cbc iv:   {iv.hex()}\naes-128-cbc:      {cbc.hex()}\n"
                f'aes decrypt:      ok "{message.decode()}"\n'
                f"chacha20 key:     {chacha_key.hex()}\nchacha20 nonce:   {nonce.hex()}\n"
                f"chacha20:         {chacha20(chacha_key, 1, nonce, message).hex()}\n"
                "chacha20 decrypt: ok\n"
                "test aes-128 (FIPS-197 C.1):     ok\ntest chacha20 (RFC 8439 2.4.2):  ok\n")
        check(f"seed={seed}", run(str(seed)), (0, want))


@sample("21-compression")
def test_compression():
    words = ["the ", "quick ", "brown ", "fox ", "jumps ", "over ", "lazy ", "dog ",
             "and ", "a ", "river ", "stone ", "green ", "field ", "under ", "sky "]

    def make_input(seed):
        state, out = seed_state(seed), bytearray()
        while len(out) < 6144:
            state = xorshift(state)
            word = words[state % 16]
            for i, ch in enumerate(word):
                if len(out) < 6144:
                    out.append(ord("\n") if state % 7 == 0 and i == len(word) - 1 else ord(ch))
        while len(out) < 7168:
            state = xorshift(state)
            out.append(state & 0xFF)
        return bytes(out) + bytes([seed & 0xFF]) * 1024

    def lzss(data):
        head, prev = [0] * 4096, [0] * 4096
        pos, n, matches, literals = 0, len(data), 0, 0
        bits = format(n, "032b")

        def hash3(p):
            return ((data[p] << 6) ^ (data[p + 1] << 3) ^ data[p + 2]) & 4095

        while pos < n:
            best_len = best_off = 0
            limit = min(n - pos, 18)
            if limit >= 3:
                candidate, steps = head[hash3(pos)], 0
                while candidate and steps < 64 and pos - (candidate - 1) <= 4096:
                    start = candidate - 1
                    m = 0
                    while m < limit and data[start + m] == data[pos + m]:
                        m += 1
                    if m > best_len:
                        best_len, best_off = m, pos - start
                        if m == limit:
                            break
                    candidate = prev[start & 4095]
                    steps += 1
            if best_len >= 3:
                bits += "1" + format(best_off - 1, "012b") + format(best_len - 3, "04b")
                matches += 1
            else:
                bits += "0" + format(data[pos], "08b")
                literals += 1
                best_len = 1
            for _ in range(best_len):
                if pos + 3 <= n:
                    h = hash3(pos)
                    prev[pos & 4095] = head[h]
                    head[h] = pos + 1
                pos += 1
        bits += "0" * (-len(bits) % 8)
        return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits), 8)), matches, literals

    def huffman_size(data):
        heap = [data.count(b) for b in set(data)]
        payload = len(data) if len(heap) == 1 else 0
        heapq.heapify(heap)
        while len(heap) > 1:
            merged = heapq.heappop(heap) + heapq.heappop(heap)
            payload += merged
            heapq.heappush(heap, merged)
        return (256 * 8 + 32 + payload + 7) // 8

    def percent(size):
        return "%.1f" % (100.0 * size / 8192 + 1e-9)

    for seed in (0, 1, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        data = make_input(seed)
        packed, matches, literals = lzss(data)
        size, packed_size = huffman_size(data), huffman_size(packed)
        want = (f"input:          8192 bytes, adler32 0x{zlib.adler32(data):08X}\n"
                f"lzss:           {len(packed)} bytes ({percent(len(packed))}%), round trip ok\n"
                f"  matches {matches}, literals {literals}\n"
                f"huffman:        {size} bytes ({percent(size)}%), round trip ok\n"
                f"lzss + huffman: {packed_size} bytes ({percent(packed_size)}%), round trip ok\n")
        check(f"seed={seed}", run(str(seed)), (0, want))


@sample("22-interpreter")
def test_interpreter():
    def brainfuck(program, data):
        tape, ptr, pc, out, read, steps = [0] * 30000, 0, 0, [], 0, 0
        jump, stack = {}, []
        for i, c in enumerate(program):
            if c == "[":
                stack.append(i)
            elif c == "]":
                j = stack.pop()
                jump[i], jump[j] = j, i
        while pc < len(program):
            steps += 1
            c = program[pc]
            if c == ">":
                ptr += 1
            elif c == "<":
                ptr -= 1
            elif c == "+":
                tape[ptr] = (tape[ptr] + 1) & 255
            elif c == "-":
                tape[ptr] = (tape[ptr] - 1) & 255
            elif c == ".":
                out.append(tape[ptr])
            elif c == ",":
                tape[ptr] = data[read] if read < len(data) else 0
                read += 1
            elif (c == "[" and tape[ptr] == 0) or (c == "]" and tape[ptr] != 0):
                pc = jump[pc]
            pc += 1
        return bytes(out), steps

    hello = "++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>.>---.+++++++..+++.>>.<-.<.+++.------.--------.>>+.>++."
    square = ",[->+>+<<]>>[-<<+>>]<[-<[->>+>+<<<]>>[-<<+>>]<]>>."
    reverse = ">,[>,]<[.<]"

    for n in (0, 1, 2, 12, 13, 1234, 9973, 10000):
        a, b = 0, 1
        for _ in range(n):
            a, b = b, (a + b) & M32
        hello_out, hello_steps = brainfuck(hello, b"")
        square_out, square_steps = brainfuck(square, bytes([n & 255]))
        reverse_out, reverse_steps = brainfuck(reverse, str(n).encode())
        want = [f"vm fibonacci(n) mod 2^32: {a} (",
                f"vm factorial(n % 13):     {math.factorial(n % 13)} (",
                f"vm primes up to n:        {sum(1 for i in range(n + 1) if is_prime(i))} (",
                f"vm gcd(n, 462):           {math.gcd(n, 462)} (",
                "vm bad source:            assemble error at line 2\n",
                "vm divide by zero:        vm error 4\n",
                f'bf hello world:           "{hello_out.decode().rstrip()}" ({hello_steps} steps)\n',
                f"bf (n & 255)^2 & 255:     {square_out[0]} ({square_steps} steps)\n",
                f'bf reverse digits of n:   "{reverse_out.decode()}" ({reverse_steps} steps)\n']
        code, got = run(str(n))
        lines = got.splitlines(keepends=True)
        check(f"n={n}", (code, [g[:len(w)] for g, w in zip(lines, want)] + lines[len(want):]), (0, want))
    check("usage", run("10001")[0], 1)


@sample("23-json")
def test_json():
    source = (SOURCE / "23-json" / "json.cpp").read_text()
    template = source.split('document_template[] = R"(')[1].split(')";')[0]
    for seed in (0, 1, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        document = template.replace("$SEED", str(seed)).replace("$RATIO", f"{seed % 1000}.{seed % 97}")
        for i in range(3):
            document = document.replace(f"$PORT{i}", str(8000 + (seed >> (i * 4)) % 1000))
        document = document.replace("$MAX", str(seed % 65536)).replace("$MIN", str(seed % 777))
        code, got = run(str(seed))
        lines = got.splitlines()
        compact = next((lines[i + 1] for i, line in enumerate(lines[:-1]) if line.startswith("compact:")), "")
        errors = [line for line in lines if line.startswith("error ")]
        ok = (code == 0 and compact.isascii() and json.loads(compact or "null") == json.loads(document)
              and lines[:1] == [f"document: {len(document)} bytes"] and "round trip: equal" in lines
              and f'query name                         "sample-{seed}"' in lines
              and f"query servers[1].port              {8000 + (seed >> 4) % 1000}" in lines
              and f"  client.name = station {seed}" in lines and "ini error line: 3" in lines
              and len(errors) == 18 and all(" at " in e and "accepted" not in e for e in errors))
        check(f"seed={seed}", ok, True, got)


@sample("24-snake")
def test_snake():
    pattern = re.compile(r"seed (\d+): score (\d+), length (\d+), steps (\d+), "
                         r"result (game over|won|step limit), trace 0x[0-9A-F]{8}\n")
    for seed in (0, 1, 1234, 0xDEADBEEF, 0xFFFFFFFF):
        first = run(str(seed), "test")
        second = run(str(seed), "test")
        m = pattern.fullmatch(first[1])
        ok = (first == second and first[0] == 0 and m is not None and int(m[1]) == seed
              and int(m[2]) == (int(m[3]) - 3) * 10 and (m[5] != "step limit" or int(m[4]) == 5000))
        check(f"seed={seed}", ok, True, f"{first}\n{second}")
    for bad in (("x",), ("1", "fast"), ("1", "test", "extra")):
        check(f"usage {bad}", run(*bad)[0], 1)


@sample("25-http_client")
def test_http_client():
    def page(n):
        values = [((n * 2654435761 + (i + 1) * 40503) & M32) % 10000 for i in range(3 + n % 6)]
        links = [f"/page?n={n + 1}"] + ([f"/page?n={n - 1}"] if n > 0 else [])
        html = (f"<!DOCTYPE html>\n<html>\n<head><title>Page {n}</title></head>\n<body>\n<h1>Values for {n}</h1>\n<ul>\n"
                + "".join(f"<li>{v}</li>\n" for v in values)
                + f'</ul>\n<p><a href="{links[0]}">next</a>'
                + (f' | <a href="{links[1]}">previous</a>' if n > 0 else "")
                + "</p>\n</body>\n</html>\n")
        return len(html), f'title "Page {n}", items {len(values)}, sum {sum(values)}, links {" ".join(links)}'

    def http_client(n):
        length, summary = page(n)
        lines = [f"line {i}: {(n + i) * (i + 3)}\n" for i in range(2 + n % 5)]
        size = 1000 + n % 3000
        posted = fnv1a((i * 7 + n * 13 + (i >> 3)) & 0xFF for i in range(size))
        return "".join(line + "\n" for line in [
            f"page: status 200, type text/html; charset=utf-8, length {length} (matches body), {summary}",
            f"async page: status 200, bytes {length}, same as sync",
            "chunked: status 200, encoding chunked, content length error 12150 (header not found), "
            f"bytes {len(''.join(lines))}, lines {len(lines)}, sum {sum((n + i) * (i + 3) for i in range(len(lines)))}",
            f"redirect: status 200, path /page?n={2 * n}, {page(2 * n)[1]}",
            f"redirect off: status 302, location /page?n={2 * n}, bytes 0",
            f"headers: seed {n}, square {n * n}, echo id matches, server sample-server, raw lines 8, "
            "missing header error 12150 (header not found)",
            f"post: status 200, sent {size}, server length {size}, server fnv 0x{posted:08X}, matches",
            'missing: status 404 Not Found, body "no page at /missing/item"',
            "cancel: status 200, received 40 of 100 bytes, error 12017 (operation cancelled)",
            "closed connection: error 12152 (invalid server response)",
            "query before send: error 12019 (incorrect handle state)",
            'crack "http://user:secret@example.com:8080/docs/index.html?lang=en#top": scheme http, host example.com, '
            'port 8080, user user, password secret, path "/docs/index.html", extra "?lang=en#top"',
            'crack "https://example.org": scheme https, host example.org, port 443, path "", extra ""',
            'crack "no scheme here": error 12006 (unrecognized scheme)',
            'crack "http://": error 12005 (invalid url)',
        ])

    for n in (0, 1, 7, 4242, 999999, 1000000):
        for _ in range(2):
            check(f"n={n}", run(str(n)), (0, http_client(n)))
    check("hex", run("0x10"), (0, http_client(16)))
    for bad in ((), ("1000001",), ("x",), ("1", "2"), ("ftp://example.com",)):
        check(f"usage {bad}", run(*bad)[0], 1)


@sample("26-sqlite3")
def test_sqlite():
    check("version", run("-version")[1].split()[:1], ["3.55.0"])
    query = ("with recursive c(i) as (select 1 union all select i + 1 from c where i < 200) "
             "select count(*), sum(i * i), group_concat(i % 7, '') filter (where i <= 20), max(i) from c;")
    want = f"200|{sum(i * i for i in range(1, 201))}|{''.join(str(i % 7) for i in range(1, 21))}|200\n"
    check("query", run(":memory:", query), (0, want))
    script = b"""create table t(id integer primary key, name text, grp int);
insert into t(name, grp) select 'n' || value, value % 3 from generate_series(1, 30);
create index t_grp on t(grp);
select grp, count(*), sum(id), rank() over (order by sum(id) desc) from t group by grp order by grp;
create virtual table f using fts5(body);
insert into f values ('the quick brown fox'), ('the lazy dog'), ('a brown dog');
select rowid from f where f match 'brown' order by rowid;
select json_extract('{"a":[1,2,{"b":"x"}]}', '$.a[2].b'), json_array_length('[1,2,3]');
.mode csv
select 'a,b', 1;
"""
    want = '0|10|165|1\n1|10|145|3\n2|10|155|2\n1\n3\nx|3\n"a,b",1\n'
    check("script", run(":memory:", stdin=script), (0, want))
    with tempfile.TemporaryDirectory() as folder:
        db = str(Path(folder) / "test.db")
        write = "create table k(v); insert into k select value * 3 from generate_series(1, 1000);"
        check("file write", run(db, write), (0, ""))
        read = "select count(*), sum(v) from k; pragma integrity_check;"
        check("file read", run(db, read), (0, "1000|1501500\nok\n"))
    check("sql error", run(":memory:", "select * from missing;")[0], 1)
    check("bad option", run("-no-such-option")[0], 1)


def enable_color():
    if not sys.stdout.isatty() or "NO_COLOR" in os.environ:
        return False
    if os.name != "nt":
        return True
    kernel32 = ctypes.windll.kernel32
    handle = kernel32.GetStdHandle(-11)
    mode = ctypes.c_uint32()
    return bool(kernel32.GetConsoleMode(handle, ctypes.byref(mode)) and kernel32.SetConsoleMode(handle, mode.value | 4))


def paint(text, code):
    return f"\033[{code}m{text}\033[0m" if COLOR else text


def variants(exe):
    """Returns the executables of a sample: NN-name.exe, or the builds NN-name-A.exe, NN-name-B.exe and so on."""
    single = BIN / f"{exe}.exe"
    return [single] if single.is_file() else sorted(BIN.glob(f"{exe}-?.exe"))


def run_sample(name, path, test):
    result = Result(name, path)
    if path is None:
        result.failures.append(("executable", "not found", []))
        return result
    global current
    current = result
    try:
        test()
    except Exception as e:
        result.failures.append(("script", f"{type(e).__name__}: {e}", []))
    return result


def report(result, verbose):
    failed_checks = sum(1 for f in result.failures if f[0] not in ("executable", "script"))
    status = paint("FAIL", "1;31") if result.failures else paint("PASS", "1;32")
    counts = f"{result.checks - failed_checks}/{result.checks}" if result.checks else "-"
    print(f"  {status}  {result.name:<24}{paint(counts.rjust(7), '2')}  {paint(f'{result.seconds:6.2f} s', '2')}")
    shown = result.failures if verbose else result.failures[:3]
    for name, reason, detail in shown:
        print(f"          {paint(name, '33')}: {reason}")
        if verbose:
            for line in detail:
                print(f"            {paint(line, '2')}")
    if len(shown) < len(result.failures):
        print(paint(f"          ... {len(result.failures) - len(shown)} more, use -v to show all", "2"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Runs the samples and compares their output with reference code.")
    parser.add_argument("bin", nargs="?", type=Path, default=ROOT / "samples" / "original",
                        help="folder with the sample executables (default: samples/original)")
    parser.add_argument("-v", "--verbose", action="store_true", help="show the full output of failed checks")
    options = parser.parse_args()
    BIN = options.bin
    if not BIN.is_dir():
        parser.error(f"{BIN} is not a folder")
    COLOR = enable_color()

    start = time.perf_counter()
    results = []
    for exe, test in SAMPLES:
        for path in variants(exe) or [None]:
            name = path.stem if path else exe
            if COLOR:
                print(f"  {paint('....', '2')}  {name}", end="\r", flush=True)
            results.append(run_sample(name, path, test))
            report(results[-1], options.verbose)

    failed = sum(1 for r in results if r.failures)
    summary = paint(f"{len(results) - failed} passed", "1;32")
    if failed:
        summary += ", " + paint(f"{failed} failed", "1;31")
    checks = sum(r.checks for r in results)
    print(f"\n  {summary}  {paint(f'{checks} checks in {time.perf_counter() - start:.1f} s', '2')}")
    sys.exit(1 if failed else 0)
