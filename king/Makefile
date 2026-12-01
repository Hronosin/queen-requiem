# KING v1 — the C engine. C11, no dependencies.
#   make test            unit tests + differential tests, with AddressSanitizer and UBSan
#   make test CC=clang   same with clang

CC      ?= cc
PYTHON  ?= python3
WARN     = -std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wno-sign-conversion
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1
SRC      = src/base.c src/bigint.c src/numfmt.c
HDR      = src/base.h src/bigint.h src/numfmt.h
BUILD    = build

.PHONY: test clean

test: $(BUILD)/test_base $(BUILD)/bigcalc
	$(BUILD)/test_base
	$(PYTHON) tests/diff_test.py $(BUILD)/bigcalc 6000 2026
	$(PYTHON) tests/diff_test.py $(BUILD)/bigcalc 6000 1

$(BUILD)/test_base: tests/test_base.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(SAN) -o $@ tests/test_base.c $(SRC) -lm

$(BUILD)/bigcalc: tests/bigcalc.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(SAN) -o $@ tests/bigcalc.c $(SRC) -lm

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
