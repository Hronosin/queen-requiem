#!/usr/bin/env python3
"""Differential test of king/src/difflib.c against Python's difflib.get_close_matches(word, cands, n=1, cutoff):
random names, typos of names, Cyrillic and other scripts, repeated letters, long words (autojunk kicks in at 200).

    python3 diff_difflib.py path/to/closematch [cases] [seed]
"""
import difflib
import random
import subprocess
import sys

ALPHABETS = ["abcde", "abcdefghijklmnopqrstuvwxyz_0123456789", "абвгдеёжз", "aаeеoо", "ab😀日", "xy"]


def word(rng, alpha, lo=0, hi=12):
    return "".join(rng.choice(alpha) for _ in range(rng.randint(lo, hi)))


def typo(rng, w, alpha):
    w = list(w)
    for _ in range(rng.randint(0, 3)):
        k = rng.randrange(3)
        i = rng.randint(0, len(w))
        if k == 0 and w:
            del w[min(i, len(w) - 1)]
        elif k == 1:
            w.insert(i, rng.choice(alpha))
        elif w:
            w[min(i, len(w) - 1)] = rng.choice(alpha)
    return "".join(w)


def main():
    binary, count = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 20000
    rng = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 2026)
    cases, lines = [], []
    for _ in range(count):
        alpha = rng.choice(ALPHABETS)
        long = rng.random() < 0.03
        base = word(rng, alpha, 150, 400) if long else word(rng, alpha)
        cands = [typo(rng, base, alpha) if rng.random() < 0.6 else word(rng, alpha, 0, 400 if long else 12)
                 for _ in range(rng.randint(0, 8))]
        if rng.random() < 0.3 and cands:
            cands.append(rng.choice(cands))             # duplicates, like a name seen in two scopes
        w = typo(rng, base, alpha)
        cutoff = rng.choice([0.6, 0.7, 0.0, 1.0, 0.5])
        got = difflib.get_close_matches(w, cands, n=1, cutoff=cutoff)
        cases.append((w, cands, got[0] if got else None))
        lines += [repr(cutoff), w.encode().hex(), str(len(cands))] + [c.encode().hex() for c in cands]
    out = subprocess.run([binary], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout.split()
    bad = 0
    for (w, cands, want), idx in zip(cases, out):
        idx = int(idx)
        mine = cands[idx] if idx >= 0 else None
        if mine != want:
            bad += 1
            if bad <= 10:
                print(f"✗ {w!r} in {cands!r}: difflib {want!r}, king {mine!r}")
    print(f"ok {count - bad}/{count} close-match cases agree with difflib")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
