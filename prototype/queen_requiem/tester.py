"""`queen test` — golden-file tests.

Every `tests/**/name.qn` is run as a separate process (exactly like a user would run it), and
everything it prints (output and errors, in order) plus its exit code is compared with
`name.out`. Optional companions:

    name.in     fed to the program as keyboard input (for `ask`)
    name.args   command-line arguments instead of the default `{file}`
                (e.g. `show {file} --to en`, or `--lang ru {file}`); `{abspath}` gives the
                full path and runs the test from ANOTHER folder (to test relative paths)

The environment is pinned so results never depend on the machine: no colours, `C` locale (so the
message language follows the program, §4.5), no QUEEN_LANG, and a fixed random seed (QUEEN_SEED).
Each test runs in a fresh temporary copy of its folder, so files a test creates (or leaves behind
after failing) never affect another test or the repository.

`queen test --update` rewrites the .out files from the current behaviour. Only do that after
reading the diff and agreeing that the NEW output is the correct one.

`queen test --engine PATH` runs the tests with another engine binary instead of this one — the C
engine (KING v1): `queen test tests/core --engine king/build/king`. The same golden files are the
ruler for both engines.
"""

import difflib
import os
import shutil
import subprocess
import sys
import tempfile

PROTOTYPE = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
ROOT = os.path.dirname(PROTOTYPE)                  # the repository: tests/ and lang/ live there
LAUNCHER = os.path.join(PROTOTYPE, "queen")


def _env():
    env = {k: v for k, v in os.environ.items() if not k.startswith(("LC_", "QUEEN_"))}
    env.update({"LANG": "C", "LC_ALL": "C", "NO_COLOR": "1", "QUEEN_SEED": "42",
                "PYTHONIOENCODING": "utf-8", "PYTHONDONTWRITEBYTECODE": "1"})
    return env


def _read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def run_one(qn, engine=None):
    """Runs one test file, returns what it printed followed by its exit code."""
    base = qn[:-3]
    folder, name = os.path.split(qn)
    args = [name]
    if os.path.exists(base + ".args"):
        args = _read(base + ".args").split()
    stdin = _read(base + ".in") if os.path.exists(base + ".in") else ""
    with tempfile.TemporaryDirectory(prefix="queen-test-") as sandbox:
        for f in os.listdir(folder):                    # fixtures live next to the test
            src = os.path.join(folder, f)
            if os.path.isfile(src):
                shutil.copy(src, sandbox)
        cwd = sandbox
        if "{abspath}" in args:
            cwd = os.path.dirname(sandbox)          # launched from elsewhere on purpose
        args = [name if a == "{file}" else os.path.join(sandbox, name) if a == "{abspath}" else a
                for a in args]
        command = [engine] if engine else [sys.executable, LAUNCHER]
        proc = subprocess.run(command + args, cwd=cwd, input=stdin,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              env=_env(), encoding="utf-8", timeout=60)
    out = proc.stdout
    if out and not out.endswith("\n"):
        out += "\n"
    return out + f"[exit {proc.returncode}]\n"


def find_tests(where):
    """All tests, and how many were left out: a folder with a `.since` file tests what came after 1.0,
    and the prototype is frozen at 1.0 (D-046)."""
    found, later = [], 0
    for dirpath, dirs, files in os.walk(where):
        if "parts" in dirs:        # a test's helper files (KING 1.2: `as file use`), not tests themselves
            dirs.remove("parts")
        newer = os.path.exists(os.path.join(dirpath, ".since"))
        for f in files:
            if f.endswith(".qn"):
                if newer:
                    later += 1
                else:
                    found.append(os.path.join(dirpath, f))
    return sorted(found), later


def main(args):
    args = list(args)
    engine = None
    if "--engine" in args:
        i = args.index("--engine")
        if i + 1 >= len(args):
            print("queen test --engine PATH")
            return 2
        engine = os.path.abspath(args[i + 1])
        del args[i:i + 2]
    update = "--update" in args
    if update and engine:
        print("--update only works with the reference engine")
        return 2
    paths = [a for a in args if not a.startswith("--")]
    where = paths[0] if paths else os.path.join(ROOT, "tests")
    tests, later = ([where], 0) if where.endswith(".qn") else find_tests(where)
    if not tests and not later:
        print(f"No tests found in {where}")
        return 1

    passed, failed, created = 0, [], 0
    for qn in tests:
        rel = os.path.relpath(qn, ROOT)
        golden = qn[:-3] + ".out"
        actual = run_one(qn, engine)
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
          + (f", {created} written" if created else "")
          + (f" ({later} skipped: newer than the prototype's 1.0)" if later else ""))
    return 1 if failed else 0
