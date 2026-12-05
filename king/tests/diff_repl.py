#!/usr/bin/env python3
"""Differential test of the interactive mode: KING v1 (C) against the reference, fed the same keystrokes.

    python3 king/tests/diff_repl.py king/build/king [count] [seed]

A session is a generated program (diff_run's generator: functions, rules, plans, classes, files, mistakes)
typed line by line, with bare expressions sprinkled in (the REPL shows their values), blank lines that
sometimes cut a block in half, and an `exit` / `выход` or just the end of input. What runs in one chunk
must still be there in the next: variables, functions, rules, objects. Both engines must print the same
on stdout and on stderr, end the same way and leave the same files behind."""
import os
import random
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diff_run  # noqa: E402

ROOT = diff_run.ROOT
ENV = {k: v for k, v in os.environ.items() if k not in ("QUEEN_LANG", "LC_ALL", "LC_MESSAGES", "LANG",
                                                         "QUEEN_NO_MENTOR", "QUEEN_QUIET", "KING_GC_STRESS")}
ENV.update(PYTHONIOENCODING="utf-8", NO_COLOR="1", QUEEN_SEED="42",
           QUEEN_LEVEL="1.0")      # the prototype is frozen at 1.0: compare what 1.0 has


def session(r):
    g = diff_run.Gen(r)
    src, stdin = g.program()
    lines = src.split("\n")
    out = []
    names = [v for v in getattr(g, "vars", {})] or ["x"]
    for ln in lines:
        top = ln and not ln[0].isspace()
        if top and out and r.random() < 0.6:
            out.append("")                     # ends the block before (the REPL needs an empty line)
        if top and r.random() < 0.15:
            out.append(r.choice(names + ["1 + 2", "[1, 2.5, \"a\"]", "nothing", "{\"k\": 1}", "length(\"кот\")",
                                         "1 / 0", "zzz", "true and 1"]))
        if not top and r.random() < 0.03:
            out.append("")                     # cuts a block in half: the rest is a new chunk
        out.append(ln)
    out.append("")
    if r.random() < 0.3:
        out += r.choice([["x"], ["  "], ["\t"], ["if true:", "    say 1"]])
    end = r.random()
    if end < 0.4:
        out.append(r.choice(["exit", "выход", "quit", "  exit  "]))
        out.append("say \"never\"")
    return "\n".join(out) + ("\n" if r.random() < 0.8 else ""), stdin


def run(cmd, stdin, cwd, gc_stress):
    env = dict(ENV)
    if gc_stress:
        env["KING_GC_STRESS"] = "1"
    try:
        p = subprocess.run(cmd, input=stdin.encode("utf-8"), capture_output=True, cwd=cwd, env=env, timeout=30)
    except subprocess.TimeoutExpired:
        return None
    return p.stdout, p.stderr, p.returncode


def files(box):
    out = {}
    for dirpath, _, fs in os.walk(box):
        for f in fs:
            full = os.path.join(dirpath, f)
            out[os.path.relpath(full, box)] = open(full, "rb").read()
    return out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    gc_stress = "--gc-stress" in sys.argv
    binary = os.path.abspath(args[0])
    count = int(args[1]) if len(args) > 1 else 300
    seed = int(args[2]) if len(args) > 2 else 2026
    r = random.Random(seed)
    failures = compared = skipped = 0
    with tempfile.TemporaryDirectory(prefix="king-diff-repl-") as tmp:
        for i in range(count):
            flags = r.choice([[], [], ["--lang", "ru"], ["--lang", "en"], ["--no-mentor"], ["--quiet"]])
            text, _ = session(r)
            results = []
            for cmd in ([sys.executable, os.path.join(ROOT, "prototype", "queen")] + flags, [binary] + flags):
                box = os.path.join(tmp, f"s{i}-{len(results)}", "p")
                os.makedirs(box)
                res = run(cmd, text, box, gc_stress and len(results) == 1)
                results.append((res, files(os.path.dirname(box))))
            (ref, ref_files), (got, king_files) = results
            if ref is None:
                skipped += 1                       # an endless loop: nothing to compare
                continue
            compared += 1
            if got == ref and ref_files == king_files:
                continue
            failures += 1
            print(f"✗ session #{i} {' '.join(flags)}")
            if got is None:
                print("  king never finished")
            else:
                for what, a, b in zip(("stdout", "stderr", "exit"), ref, got):
                    if a != b:
                        print(f"  {what}:\n    reference: {a!r:.800}\n    king:      {b!r:.800}")
            keep = os.path.join(os.path.dirname(binary), f"failing_repl_{i}.in")
            with open(keep, "w", encoding="utf-8") as f:
                f.write(text)
            print(f"  input saved as {keep} (flags: {' '.join(flags)})")
            if failures > 10:
                break
        shutil.rmtree(tmp, ignore_errors=True)
    mode = ", Episode X at every statement" if gc_stress else ""
    print(f"ok {compared - failures}/{compared} sessions: king repl == queen repl (seed {seed}{mode}; "
          f"{skipped} timed out)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
