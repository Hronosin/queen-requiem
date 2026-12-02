# KING v1 — the engine of Queen Requiem 1.0 👑

The engine behind the `queen` command, written in **C11** with no dependencies (decision D-025). Inside it lives
**VMOON** (*Virtual Machine Of Ordered Nodes*, D-028), cleaned up by **Episode X** (the GC, D-029).

It passes every golden test in `../tests` byte for byte, and since 1.0 it *is* the implementation (D-046).
It got there by being compared, program by program, with the Python engine it replaced — now the
[QR Prototype](../prototype/README.md), retired with honours and kept as the ruler for everything 1.0 can do.

```bash
make                   # (in the repository root) ./queen — -O2, the lang/ files built in
make test              # here: unit + golden + differential tests on a build with ASan and UBSan
```

## Milestones

1. ✅ **Base layer** — `src/base.*` (byte buffers, dynamic arrays, UTF-8, string hash map),
   `src/bigint.*` (unlimited integers: Knuth division, floor semantics, correctly rounded conversion to
   fractions), `src/numfmt.*` (shortest round-trip printing of fractions, identical to the reference).
   Messages for humans moved to `../lang/messages.*`, shared by both engines.
2. ✅ **Lexer and parser** — `src/lexer.c`, `src/parser.c` (ports of the reference, function by function),
   `src/support.c` (language maps, message catalog, error reports), `src/astdump.c`, `src/main.c`,
   `src/unicode_tables.c` (generated from Python by `tools/gen_unicode.py`). `king check file.qn [--ast]`
   prints exactly what `queen check` prints.
3. ✅ **VMOON + Episode X** — `src/compile.c` (parse tree → bytecode, one function at a time),
   `src/vm.c` (the VM loop, runtime errors and the autopsy), `src/value.c` (managed objects, scopes,
   dictionaries that keep their order, and **Episode X** stage 1: mark-and-sweep at the start of every statement),
   `src/num.c` (64-bit fast paths, big integers on overflow, Python's exact int-vs-fraction comparisons),
   `src/display.c` (how values look, equality, `inspect`), `src/weathergirl.c` (the core functions, and
   Python's Mersenne Twister so that seeded `random` gives the same numbers). `king file.qn` runs programs:
   variables, conditions, loops, functions and closures, recursion, lists, dictionaries, texts in any script,
   `ask`, `inspect`, `use`, with the same output, the same error reports and the same autopsies.
4. ✅ **Teacher errors, the rest** — `src/difflib.c`, a port of Python's `difflib.get_close_matches`
   (SequenceMatcher with its "popular element" rule), so "did you mean ...?" suggests the same name or key;
   `--no-mentor` (D-036) in both engines; the magnifying glass, the REPL greeting, the CLI help and the advice
   heading moved from code to `../lang/messages.*` (section `[inspect]`), and `king` reads them from there too.
5. ✅ Plans, rules, classes, files → every golden test passes, then KING v1 becomes the default.
   - ✅ **Part 1: plans and rules** (spec 0.8: `need`, `else:`). A plan plays each move in a nested run of the
     VM with its own error handler, so a failed move costs nothing but a `longjmp`; leaving a move with
     `break`/`continue`/`return` is compiled into an exit that passes through every plan on the way, marking
     each move as worked. `when` rules are checked after every command, exactly where the reference checks
     them (a condition with side effects runs the same number of times); a function's local rules are dropped
     when it returns — or when a plan unwinds it after an error.
   - ✅ **Part 2: classes** (spec 0.9: `self.new = ...` in methods, defaults that see the fields above, `is`).
     An object keeps its fields in a parentless scope (so they stay in order); a field default runs in a hidden
     frame that shows the caller's scope in the autopsy, like the reference; `init` runs as an ordinary frame
     whose call gives back the object.
   - ✅ **Part 3a: files** (`use files`): read/lines/write/append/exists/delete/save/load. JSON is written
     and read exactly like Python's `json` module, down to the line a broken file is reported at; checked by
     `tests/diff_json.py` (random and deliberately broken data files) and by `diff_run.py`, which now also
     compares the files both engines leave behind.
   - ✅ **Part 3b: the interactive mode, `show`, `help`, `version`.** A REPL session keeps one VM: each chunk
     is compiled into the same main scope, its tree stays alive (functions and rules made in it are used
     later), and after an error the VM unwinds the way the reference's `finally` blocks do. Checked by
     `tests/diff_repl.py`: generated sessions typed line by line into both engines.
   - ✅ **1.0: KING v1 is `queen`** (D-046). The keyword maps and messages are built into the binary
     (`tools/embed.c`), so one file runs anywhere; `queen test` is in C too (`src/tester.c`); the Python engine
     moved to `../prototype`.

## Testing

```bash
make test              # unit tests, golden tests and differential tests, with AddressSanitizer and UBSan
make test CC=clang SAN=-O2
make release           # build/release/queen (what `make` in the root copies to ./queen)
build/king test ../tests/core --engine ../prototype/queen   # the golden tests, run by the prototype
```

`tests/diff_test.py` throws thousands of random cases at the C code (`tests/bigcalc.c`) and compares every
answer with the prototype's own arithmetic — big-number operations, conversions, and how fractions are
printed. It has already caught three real bugs (see decisions D-032).

`tests/diff_check.py` runs `king check --ast` and `queen check --ast` on every test and example program and on
thousands of randomly broken versions of them (deleted characters, stray quotes and brackets, broken indents,
Arabic digits, invisible characters, `İ` and the Kelvin sign…): parse trees, error reports and exit codes must be
byte-for-byte identical (D-033).

`tests/diff_difflib.py` checks the "did you mean" port against Python's own difflib on random names, typos,
several scripts and long words (where difflib starts ignoring "popular" letters).

`tests/diff_run.py` runs programs in both engines and compares everything they print and their exit codes: every
test and example program (in a fresh copy of its folder), thousands of **generated** programs (numbers small,
huge and fractional; texts in Latin, Cyrillic, CJK, emoji; lists, dictionaries, closures, recursion up to and past
the depth limit, every loop, Weathergirl functions with good and bad arguments, `ask`, seeded `random`; English
and Russian programs, read in both message languages, with and without `--no-mentor`, with typos in names and
keys so the "did you mean" hints are compared too) and **mutants** of the real programs (another operator,
number or word, a line dropped or doubled). `king/tests/programs/` holds hand-written stress programs for the
edges (64-bit overflow, exact decimal expansions in `inspect`, dictionary key identity, cycles, the path to death).
With `--gc-stress` Episode X collects at *every* statement: under AddressSanitizer an object freed while still in
use would crash at once.

Two runs of the same program on KING v1 vs the prototype, `-O2` (one machine, rough):

| program | `king` | `queen` |
|---|---|---|
| 300 000 rounds making dictionaries, cyclic lists and closures | 0.26 s, 17 MB | 3.1 s, 15 MB |
| `fib(25)` + a million-round `while` | 0.15 s | 4.6 s |

