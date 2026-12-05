#!/usr/bin/env python3
"""Differential test of the KING v1 front end: `king check --ast` must print exactly what the reference
`queen check --ast` prints (parse tree, or the error report) and exit with the same code — on every test
and example program, AND on thousands of randomly broken versions of them.

    python3 diff_check.py path/to/king [mutants] [seed]
"""
import contextlib
import io
import os
import random
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "prototype"))

ENV = {"LANG": "C", "LC_ALL": "C", "NO_COLOR": "1",
       "QUEEN_LEVEL": "1.0"}   # the prototype is frozen at 1.0: KING speaks only the language of 1.0 (D-048)
os.environ.update(ENV)
os.environ.pop("QUEEN_LANG", None)

from queen_requiem import cli  # noqa: E402

POOL = ['"', "'", "«", "»", "“", "”", "„", "{", "}", "{{", "}}", "(", ")", "[", "]", ":", ",", ".", "=",
        "==", "+=", "+", "-", "*", "**", "/", "%", "<", ">", "#", "\\", "\\n", "\t", " ", "    ", "\n", "_",
        "0", "1.5", "007", "1_000", ".5", "1e5", "٣", "²", "x", "é", "Я", "ё", "Ё", "İ", "K", " ",
        "​", "\x0b", "\x00", "@", "$", "?", "!", "😀", "if ", "else ", "else if ", "иначе если ",
        "for each ", "для каждого ", "plan ", "move:", "fail:", "else:", "провал:", "иначе:", "need ", "нужно ", "надо ", " is ", " это ", "self.x = ", "resign", "when ", "tactic ", "enable ",
        "class ", "self", "super.", "func ", "return ", "break", "continue", "let ", "запомни ", "say ",
        "ask ", "not in ", " and ", " or ", "true", "nothing", "ничего", "in ", "{x}", "{1 +}", "{ x}", "\r",
        "\r\n", "﻿", "IF ", "Для Каждого ", "//", "/*", "*/", "/* c */", "/*\n", "\n*/", "/* /* */",
        "*/ ", " // x", "#/*", "/*#*/", "\"/*\"", "**/", "*/*"]


def reference(path, ast=True):
    out, err = io.StringIO(), io.StringIO()
    args = ["check", path] + (["--ast"] if ast else [])
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = cli.main(args)
    return out.getvalue().encode("utf-8"), err.getvalue().encode("utf-8"), code


def king(binary, path, ast=True):
    args = [binary, "check", path] + (["--ast"] if ast else [])
    env = dict(os.environ, **ENV)
    p = subprocess.run(args, capture_output=True, env=env, timeout=30)
    return p.stdout, p.stderr, p.returncode


def mutate(text, rng):
    for _ in range(rng.randint(1, 3)):
        lines = text.split("\n")
        op = rng.randrange(8)
        pos = rng.randint(0, len(text)) if text else 0
        if op == 0 and text:                                     # delete a character
            text = text[:pos] + text[pos + 1:]
        elif op == 1:                                            # insert something nasty
            text = text[:pos] + rng.choice(POOL) + text[pos:]
        elif op == 2 and text:                                   # replace a character
            text = text[:pos] + rng.choice(POOL) + text[pos + 1:]
        elif op == 3 and len(lines) > 1:                         # duplicate / delete / swap lines
            i = rng.randrange(len(lines))
            kind = rng.randrange(3)
            if kind == 0:
                lines.insert(i, lines[i])
            elif kind == 1:
                del lines[i]
            elif i + 1 < len(lines):
                lines[i], lines[i + 1] = lines[i + 1], lines[i]
            text = "\n".join(lines)
        elif op == 4 and lines:                                  # break the indentation
            i = rng.randrange(len(lines))
            lines[i] = rng.choice(["", " ", "  ", "\t", "        "]) + lines[i].lstrip(" \t") \
                if rng.random() < 0.7 else lines[i] + rng.choice([" ", "\t"])
            text = "\n".join(lines)
        elif op == 5:                                            # truncate
            text = text[:pos]
        elif op == 6 and lines:                                  # glue two lines
            i = rng.randrange(len(lines))
            if i + 1 < len(lines):
                lines[i] = lines[i] + " " + lines.pop(i + 1)
            text = "\n".join(lines)
        else:                                                    # sprinkle several tokens
            for _ in range(rng.randint(2, 5)):
                p2 = rng.randint(0, len(text))
                text = text[:p2] + rng.choice(POOL) + text[p2:]
    return text


def main():
    binary = os.path.abspath(sys.argv[1])
    mutants = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 2026
    files = []
    for folder in ("tests", "examples"):
        for dirpath, _, names in os.walk(os.path.join(ROOT, folder)):
            if os.path.exists(os.path.join(dirpath, ".since")):
                continue                      # newer than 1.0: the prototype doesn't know it
            files += [os.path.join(dirpath, n) for n in sorted(names) if n.endswith(".qn")]
    files.sort()
    rng = random.Random(seed)
    failures, total = [], 0

    def compare(path, label):
        nonlocal total
        total += 1
        ref, got = reference(path), king(binary, path)
        if ref != got:
            failures.append((label, path, ref, got))

    for f in files:
        compare(f, os.path.relpath(f, ROOT))
    sources = [open(f, encoding="utf-8").read() for f in files]
    with tempfile.TemporaryDirectory(prefix="king-check-") as tmp:
        for k in range(mutants):
            text = mutate(rng.choice(sources), rng)
            path = os.path.join(tmp, f"m{k}.qn")
            data = text.encode("utf-8", "surrogatepass")
            if rng.random() < 0.01:                              # sometimes not UTF-8 at all
                data = data + b"\xff\xfe"
            with open(path, "wb") as fh:
                fh.write(data)
            compare(path, f"mutant #{k}")
            if len(failures) >= 5:
                break
            if failures and failures[-1][1] == path:             # keep the evidence
                keep = os.path.join(ROOT, "king", "build", f"failing_m{k}.qn")
                with open(keep, "wb") as fh:
                    fh.write(data)
    for label, path, ref, got in failures:
        print(f"FAIL {label}")
        for name, a, b in (("stdout", ref[0], got[0]), ("stderr", ref[1], got[1])):
            if a != b:
                print(f"   {name} reference: {a.decode('utf-8', 'replace')[:600]!r}")
                print(f"   {name} king:      {b.decode('utf-8', 'replace')[:600]!r}")
        if ref[2] != got[2]:
            print(f"   exit reference {ref[2]}, king {got[2]}")
    print(f"{'FAIL' if failures else 'ok'} {total - len(failures)}/{total} programs: king check == queen check "
          f"({len(files)} real, {total - len(files)} broken on purpose, seed {seed})")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
