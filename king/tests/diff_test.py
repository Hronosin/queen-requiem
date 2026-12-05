#!/usr/bin/env python3
"""Differential test: thousands of random big-number and float-formatting cases, computed both by the
C base layer (bigcalc) and by Python — the reference engine's own arithmetic. Every line must match.

    python3 diff_test.py ./bigcalc [cases] [seed]
"""
import math
import random
import struct
import subprocess
import sys

if hasattr(sys, "set_int_max_str_digits"):
    sys.set_int_max_str_digits(0)


def rand_int(rng):
    kind = rng.random()
    if kind < 0.25:
        n = rng.randint(-1000, 1000)
    elif kind < 0.45:                                  # around limb / int64 boundaries
        base = rng.choice([2**31, 2**32, 2**53, 2**63, 2**64, 2**96, 10**9, 10**18])
        n = base + rng.randint(-3, 3)
    elif kind < 0.85:
        n = rng.getrandbits(rng.randint(1, 300))
    else:
        n = rng.getrandbits(rng.randint(300, 3000))
    if rng.random() < 0.15:                            # long runs of ones/zeros stress carries and qhat
        n = (1 << rng.randint(1, 400)) - rng.choice([0, 1])
    return -n if rng.random() < 0.5 else n


def py_repr(d):
    return repr(d)


def py_double(x):
    try:
        return py_repr(float(x))
    except OverflowError:
        return "OVERFLOW"


def py_truediv(a, b):
    try:
        r = a / b
    except OverflowError:
        return "OVERFLOW"
    return py_repr(r)


def to_base(a, base):
    digits = "0123456789abcdefghijklmnopqrstuvwxyz"
    if a == 0:
        return "0"
    n, out = abs(a), []
    while n:
        n, d = divmod(n, base)
        out.append(digits[d])
    return ("-" if a < 0 else "") + "".join(reversed(out))


def main():
    binary = sys.argv[1]
    cases = int(sys.argv[2]) if len(sys.argv) > 2 else 4000
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 2026
    rng = random.Random(seed)
    lines, expected = [], []
    for _ in range(cases):
        a, b = rand_int(rng), rand_int(rng)
        op = rng.choice(["add", "sub", "mul", "cmp", "divmod", "truediv", "todouble", "pow", "repr", "repr",
                         "and", "or", "xor", "shl", "shr", "tobase", "frombase"])
        if op in ("divmod", "truediv") and b == 0:
            b = 7
        if op == "add":
            lines.append(f"add {a} {b}"); expected.append(str(a + b))
        elif op == "sub":
            lines.append(f"sub {a} {b}"); expected.append(str(a - b))
        elif op == "mul":
            lines.append(f"mul {a} {b}"); expected.append(str(a * b))
        elif op == "cmp":
            lines.append(f"cmp {a} {b}"); expected.append(str((a > b) - (a < b)))
        elif op == "divmod":
            q, m = divmod(a, b)
            lines.append(f"divmod {a} {b}"); expected.append(f"{q} {m}")
        elif op == "truediv":
            lines.append(f"truediv {a} {b}"); expected.append(py_truediv(a, b))
        elif op == "todouble":
            lines.append(f"todouble {a}"); expected.append(py_double(a))
        elif op in ("and", "or", "xor"):            # bits (1.4): Python's ints are the reference
            r = a & b if op == "and" else a | b if op == "or" else a ^ b
            lines.append(f"{op} {a} {b}"); expected.append(str(r))
        elif op in ("shl", "shr"):
            n = rng.randint(0, 300)
            lines.append(f"{op} {a} {n}"); expected.append(str(a << n if op == "shl" else a >> n))
        elif op in ("tobase", "frombase"):
            base = rng.randint(2, 36)
            digits = to_base(a, base)
            if op == "tobase":
                lines.append(f"tobase {a} {base}"); expected.append(digits)
            else:
                d = digits.lstrip("-")
                d = "".join(c.upper() if rng.random() < 0.5 else c for c in d)
                lines.append(f"frombase {d} {base}"); expected.append(str(int(d, base)))
        elif op == "pow":
            base, e = rng.randint(-50, 50), rng.randint(0, 200)
            lines.append(f"pow {base} {e}"); expected.append(str(base ** e))
        else:                                          # random double bit patterns, plus "nice" numbers
            if rng.random() < 0.5:
                bits = rng.getrandbits(64)
                d = struct.unpack("<d", struct.pack("<Q", bits))[0]
                if math.isnan(d) or math.isinf(d):
                    d = 1.0
            else:
                d = round(rng.uniform(-1e6, 1e6), rng.randint(0, 6)) * 10 ** rng.randint(-20, 20)
            bits = struct.unpack("<Q", struct.pack("<d", d))[0]
            lines.append(f"repr {bits:016x}"); expected.append(py_repr(d))
    out = subprocess.run([binary], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True)
    got = out.stdout.split("\n")[:-1]
    bad = [(l, e, g) for l, e, g in zip(lines, expected, got) if e != g]
    if len(got) != len(expected):
        print(f"FAIL bigcalc printed {len(got)} lines, expected {len(expected)}")
        return 1
    for l, e, g in bad[:10]:
        print(f"FAIL {l[:120]}\n   want {e[:120]}\n   got  {g[:120]}")
    print(f"{'FAIL' if bad else 'ok'} {len(expected) - len(bad)}/{len(expected)} random cases match the reference (seed {seed})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
