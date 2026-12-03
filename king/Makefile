# KING v1 — the C engine of Queen Requiem. C11, no dependencies.
#   make                 build/release/queen: the `queen` command (-O2, lang/ built in)
#   make test            unit tests + golden tests + differential tests against the prototype,
#                        on a separate build with ASan and UBSan (build/king)
#   make test CC=clang   same with clang

CC      ?= cc
PYTHON  ?= python3
WARN     = -std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wno-sign-conversion
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1
SRC      = src/base.c src/bigint.c src/numfmt.c
HDR      = src/base.h src/bigint.h src/numfmt.h
FRONT    = src/unicode_tables.c src/support.c src/lexer.c src/parser.c src/astdump.c src/main.c
FRONTH   = src/front.h src/unicode.h
VMOON    = src/value.c src/num.c src/display.c src/compile.c src/vm.c src/weathergirl.c src/files.c src/difflib.c \
           src/tester.c src/pointer.c src/clib.c
LANGS    = ../lang/en.map ../lang/ru.map ../lang/messages.en ../lang/messages.ru ../lib/raylib.redo ../lib/window.qn
RELEASE  = -O2 -DNDEBUG
VMOONH   = src/vm.h
BUILD    = build

.PHONY: release test clean testlib

release: $(BUILD)/release/queen

# the C library tests/redo calls (D-056): built here, never shipped
TESTLIB = ../tests/redo/parts/libqrtest.so
testlib: $(TESTLIB)

$(TESTLIB): ../tests/redo/parts/qrtest.c
	$(CC) -std=c11 -O2 -shared -fPIC -o $@ $<

$(BUILD)/release/queen: $(SRC) $(HDR) $(FRONT) $(FRONTH) $(VMOON) $(VMOONH) $(BUILD)/lang_embed.c | $(BUILD)
	mkdir -p $(BUILD)/release
	$(CC) $(WARN) $(RELEASE) -Isrc -o $@ $(SRC) $(FRONT) $(VMOON) $(BUILD)/lang_embed.c -lm -ldl

$(BUILD)/embed: tools/embed.c | $(BUILD)
	$(CC) -std=c11 -O1 -o $@ tools/embed.c

$(BUILD)/lang_embed.c: $(BUILD)/embed $(LANGS)
	$(BUILD)/embed $@ $(LANGS)

test: $(BUILD)/test_base $(BUILD)/bigcalc $(BUILD)/closematch $(BUILD)/king $(TESTLIB)
	$(BUILD)/test_base
	cd .. && $(abspath $(BUILD)/king) test tests
	$(BUILD)/king check ../lib/raylib.redo
	$(BUILD)/king check ../lib/window.qn
	$(PYTHON) tests/diff_difflib.py $(BUILD)/closematch 20000 2026
	$(PYTHON) tests/diff_test.py $(BUILD)/bigcalc 6000 2026
	$(PYTHON) tests/diff_test.py $(BUILD)/bigcalc 6000 1
	$(PYTHON) tests/diff_check.py $(BUILD)/king
	$(PYTHON) tests/diff_run.py $(BUILD)/king 1500 2026
	$(PYTHON) tests/diff_run.py $(BUILD)/king 400 7 --gc-stress
	$(PYTHON) tests/diff_json.py $(BUILD)/king 1500 2026
	$(PYTHON) tests/diff_repl.py $(BUILD)/king 300 2026
	$(PYTHON) tests/diff_repl.py $(BUILD)/king 100 7 --gc-stress

king: $(BUILD)/king

$(BUILD)/king: $(SRC) $(HDR) $(FRONT) $(FRONTH) $(VMOON) $(VMOONH) $(BUILD)/lang_embed.c | $(BUILD)
	$(CC) $(WARN) $(SAN) -Isrc -o $@ $(SRC) $(FRONT) $(VMOON) $(BUILD)/lang_embed.c -lm -ldl

$(BUILD)/test_base: tests/test_base.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(SAN) -o $@ tests/test_base.c $(SRC) -lm -ldl

$(BUILD)/bigcalc: tests/bigcalc.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(SAN) -o $@ tests/bigcalc.c $(SRC) -lm -ldl

$(BUILD)/closematch: tests/closematch.c src/difflib.c src/base.c src/vm.h | $(BUILD)
	$(CC) $(WARN) $(SAN) -o $@ tests/closematch.c src/difflib.c src/base.c -lm -ldl

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
