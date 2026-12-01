"""`queen test` — golden-file tests.

Every `tests/**/name.qn` is run as a separate process (exactly like a user would run it), and
everything it prints (output and errors, in order) plus its exit code is compared with
`name.out`. Optional companions:

    name.in     fed to the program as keyboard input (for `ask`)
    name.args   command-line arguments instead of the default `{file}`
                (e.g. `show {file} --to en`, or `--lang ru {file}`)

The environment is pinned so results never depend on the machine: no colours, `C` locale (so the
message language follows the program, §4.5), no QUEEN_LANG, and a fixed random seed (QUEEN_SEED).

`queen test --update` rewrites the .out files from the current behaviour. Only do that after
reading the diff and agreeing that the NEW output is the correct one.
"""

import difflib
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
LAUNCHER = os.path.join(ROOT, "queen")


def _env():
    env = {k: v for k, v in os.environ.items() if not k.startswith(("LC_", "QUEEN_"))}
    env.update({"LANG": "C", "LC_ALL": "C", "NO_COLOR": "1", "QUEEN_SEED": "42",
                "PYTHONIOENCODING": "utf-8", "PYTHONDONTWRITEBYTECODE": "1"})
    return env


def _read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def run_one(qn):
    """Runs one test file, returns what it printed followed by its exit code."""
    base = qn[:-3]
    folder, name = os.path.split(qn)
    args = [name]
    if os.path.exists(base + ".args"):
        args = _read(base + ".args").split()
        args = [name if a == "{file}" else a for a in args]
    stdin = _read(base + ".in") if os.path.exists(base + ".in") else ""
    proc = subprocess.run([sys.executable, LAUNCHER] + args, cwd=folder, input=stdin,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          env=_env(), encoding="utf-8", timeout=60)
    out = proc.stdout
    if out and not out.endswith("\n"):
        out += "\n"
    return out + f"[exit {proc.returncode}]\n"


def find_tests(where):
    found = []
    for dirpath, _, files in os.walk(where):
        for f in files:
            if f.endswith(".qn"):
                found.append(os.path.join(dirpath, f))
    return sorted(found)


def main(args):
    update = "--update" in args
    paths = [a for a in args if not a.startswith("--")]
    where = paths[0] if paths else os.path.join(ROOT, "tests")
    tests = [where] if where.endswith(".qn") else find_tests(where)
    if not tests:
        print(f"No tests found in {where}")
        return 1

    passed, failed, created = 0, [], 0
    for qn in tests:
        rel = os.path.relpath(qn, ROOT)
        golden = qn[:-3] + ".out"
        actual = run_one(qn)
        if not os.path.exists(golden) or update:
            old = _read(golden) if os.path.exists(golden) else None
            if old != actual:
                with open(golden, "w", encoding="utf-8") as f:
                    f.write(actual)
                created += 1
                print(f"  ✎ {rel}  ({'updated' if old is not None else 'new'})")
            else:
                passed += 1
            continue
        expected = _read(golden)
        if expected == actual:
            passed += 1
        else:
            failed.append(rel)
            print(f"  ✗ {rel}")
            diff = difflib.unified_diff(expected.splitlines(), actual.splitlines(),
                                        "expected", "actual", lineterm="")
            for line in diff:
                print("      " + line)

    total = len(tests)
    print()
    print(f"👑 {passed}/{total} passed" + (f", {len(failed)} failed" if failed else "")
          + (f", {created} written" if created else ""))
    return 1 if failed else 0
