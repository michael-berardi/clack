.PHONY: all test bench install clean

PREFIX ?= /usr/local

all:
	./build.sh

test: all
	./tests/run_tests.sh

bench: all
	./bench/run_bench.sh

install: all
	mkdir -p $(PREFIX)/bin $(PREFIX)/share/clack/runtime
	cp build/clack $(PREFIX)/bin/clack
	cp runtime/clack_* $(PREFIX)/share/clack/runtime/

clean:
	rm -rf build tests/tmp bench/tmp
