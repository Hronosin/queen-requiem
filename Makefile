# Queen Requiem — `make` builds the `queen` command: KING v1, C11, no dependencies.
#   make              ./queen (and the little C library the Redo tests call)
#   make install      copies it to $(PREFIX)/bin (default ~/.local/bin)
#   make test         golden tests with ./queen, then king/'s full set: the same on a build with
#                     ASan and UBSan, and differential tests against the prototype (needs Python 3)
#   make clean
PREFIX ?= $(HOME)/.local

.PHONY: all queen install uninstall test clean

all: queen

queen:
	$(MAKE) -C king release testlib
	cp king/build/release/queen queen

install: queen
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	cp queen $(DESTDIR)$(PREFIX)/bin/queen

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/queen

test: queen
	./queen test
	$(MAKE) -C king test

clean:
	$(MAKE) -C king clean
	rm -f queen
