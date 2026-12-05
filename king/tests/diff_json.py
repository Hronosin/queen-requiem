#!/usr/bin/env python3
"""Differential test of `use files`: KING v1 (C) against the reference on random JSON files.

    python3 king/tests/diff_json.py king/build/king [count] [seed]

Each case is a data file (valid JSON written in many styles, or JSON broken on purpose: cut, glued,
with stray characters, control characters, half-surrogates, a BOM, "\\r\\n" line ends, nesting around the
1000-level limit, odd numbers, bytes that aren't UTF-8). One QUEEN program reads it as lines, loads it,
saves it again and reads that back. Both engines must print the same, fail the same way (down to the line
a broken file is reported at) and leave byte-identical files behind."""
import json
import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diff_run  # noqa: E402

PROGRAM = """use files
say lines("d.json")
let x = load("d.json")
say x
save("o.json", x)
say read("o.json") == read("o.json")
say load("o.json") == x
say exists("o.json"), exists("nope.json")
delete("o.json")
say exists("o.json")
"""

WORDS = ["héllo", "", "a\"b", "back\\slash", "tab\there", "new\nline", "😀", "\x00", "\x1f", "\x7f", " ",
         "\u0085", "кот", "\ud800", "\udfff", "/", "\b\f\r"]
NUMBERS = [0, -0.0, 1, -1, 0.1, 1e16, 1e-5, 2.5e-300, 1.7976931348623157e308, 10 ** 30, -(10 ** 25), 123456789,
           0.30000000000000004, 1e22, 5e-324]


def value(r, depth=0):
    k = r.randrange(9 if depth < 4 else 5)
    if k == 0: return None
    if k == 1: return r.choice([True, False])
    if k in (2, 3): return r.choice(NUMBERS)
    if k == 4: return r.choice(WORDS)
    if k in (5, 6): return [value(r, depth + 1) for _ in range(r.randrange(4))]
    return {r.choice(WORDS + ["k", "key", "x"]): value(r, depth + 1) for _ in range(r.randrange(4))}


RAW_NUMBERS = ["-0", "01", "1.", ".5", "-", "1e", "1e+", "1E5", "-1.5e-3", "1e400", "-1e400", "1e-400", "NaN",
               "Infinity", "-Infinity", "nul", "tru", "9" * 60, "-" + "7" * 40, "0.0000000000000000000001",
               "123456789012345678901234567890.5", "2e308"]
NOISE = list('[]{},:" \\\n\t\ru0123456789abcdefABCDEF.-+eENIxyzé') + ["\\u", "\\ud800", "\\udc00", "\\ud83d\\ude00",
         "\\uZZZZ", "\\x", "//", "\x01", " ", "\x85"]


def deep(r):
    n = r.choice([999, 1000, 1001, 1002, r.randrange(1, 1100)])
    open_, close = r.choice([("[", "]"), ("{\"a\":", "}")]) if r.random() < 0.7 else ("[", "]")
    inner = r.choice(["1", "", "\"x\""]) if open_ == "[" else "1"
    text = open_ * n + inner + close * n
    if r.random() < 0.3:
        i = r.randrange(len(text))
        text = text[:i] + r.choice(NOISE) + "\n" + text[i:]
    return text


def case(r):
    k = r.randrange(10)
    if k == 0:
        return deep(r).encode("utf-8")
    if k == 1:
        v = r.choice(RAW_NUMBERS)
        return r.choice([v, f"[{v}]", f"{{\"n\": {v}}}", f"[1, {v}, 2]"]).encode("utf-8")
    text = json.dumps(value(r), ensure_ascii=r.random() < 0.3, indent=r.choice([None, 0, 1, 2, 4, "\t"]),
                      separators=r.choice([None, (",", ":"), (" , ", " : ")]))
    if r.random() < 0.6:                                 # break it
        for _ in range(r.randint(1, 3)):
            i = r.randrange(len(text) + 1)
            m = r.randrange(5)
            if m == 0: text = text[:i] + r.choice(NOISE) + text[i:]
            elif m == 1: text = text[:i] + text[i + 1:]
            elif m == 2: text = text[:i]
            elif m == 3: text = text + r.choice(["", " ", "\n", "x", " []", "\n\n1"])
            else: text = text[:i] + "\n" + text[i:]
    data = text.encode("utf-8", "surrogatepass")
    if r.random() < 0.1: data = b"\xef\xbb\xbf" + data
    if r.random() < 0.15: data = data.replace(b"\n", r.choice([b"\r\n", b"\r"]))
    if r.random() < 0.05:
        i = r.randrange(len(data) + 1)
        data = data[:i] + r.choice([b"\xff", b"\xc3", b"\xed\xa0\x80", b"\xc0\xaf"]) + data[i:]
    return data


def main():
    binary = os.path.abspath(sys.argv[1])
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 2000
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 2026
    r = random.Random(seed)
    stats = {"compared": 0, "timeout": 0}
    failures = 0
    with tempfile.TemporaryDirectory(prefix="king-diff-json-") as tmp:
        for i in range(count):
            folder = tempfile.mkdtemp(dir=tmp)
            data = case(r)
            with open(os.path.join(folder, "d.json"), "wb") as f:
                f.write(data)
            with open(os.path.join(folder, "p.qn"), "w", encoding="utf-8") as f:
                f.write(PROGRAM)
            copies = lambda folder=folder: diff_run.fresh_copy(tmp, folder, "p.qn")
            if not diff_run.compare(binary, copies, "", r.choice([None, "ru"]), f"json #{i}", stats):
                failures += 1
                keep = os.path.join(os.path.dirname(binary), f"failing_json_{i}.json")
                with open(keep, "wb") as f:
                    f.write(data)
                print(f"  saved as {keep}")
                if failures > 20:
                    break
    print(f"ok {stats['compared'] - failures}/{stats['compared']} data files: king == queen (seed {seed})")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
