# KING v1 — the C engine (work in progress)

The second engine for Queen Requiem, written in **C11** with no dependencies (decision D-025). Inside it lives
**VMOON** (*Virtual Machine Of Ordered Nodes*, D-028), cleaned up by **Episode X** (the GC, D-029).

It is "done" when it passes every golden test in `../tests` byte for byte. Until then the Python engine in
`../queen_requiem` is the reference: when the two disagree, the reference is right (or the spec gets a bug fix).

## Milestones

1. ✅ **Base layer** — `src/base.*` (byte buffers, dynamic arrays, UTF-8, string hash map),
   `src/bigint.*` (unlimited integers: Knuth division, floor semantics, correctly rounded conversion to
   fractions), `src/numfmt.*` (shortest round-trip printing of fractions, identical to the reference).
   Messages for humans moved to `../lang/messages.*`, shared by both engines.
2. ✅ **Lexer and parser** — `src/lexer.c`, `src/parser.c` (ports of the reference, function by function),
   `src/support.c` (language maps, message catalog, error reports), `src/astdump.c`, `src/main.c`,
   `src/unicode_tables.c` (generated from Python by `tools/gen_unicode.py`). `king check file.qn [--ast]`
   prints exactly what `queen check` prints.
3. Bytecode compiler + VMOON → the core tests pass.
4. Teacher errors and autopsies, byte for byte.
5. Plans, rules, dictionaries, classes, files → 165/165, then KING v1 becomes the default.

## Testing

```bash
make test              # unit tests + differential tests, with AddressSanitizer and UBSan
make test CC=clang SAN=-O2
```

`tests/diff_test.py` throws thousands of random cases at the C code (`tests/bigcalc.c`) and compares every
answer with the reference engine's own arithmetic — big-number operations, conversions, and how fractions are
printed. It has already caught three real bugs (see decisions D-032).

`tests/diff_check.py` runs `king check --ast` and `queen check --ast` on every test and example program and on
thousands of randomly broken versions of them (deleted characters, stray quotes and brackets, broken indents,
Arabic digits, invisible characters, `İ` and the Kelvin sign…): parse trees, error reports and exit codes must be
byte-for-byte identical (D-033).
