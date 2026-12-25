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
	cp runtime/clack_rt.h runtime/clack_rt.c runtime/clack_net.c runtime/clack_http.c runtime/clack_thread.c runtime/clack_ml.c runtime/clack_std.c runtime/clack_check.c runtime/clack_wasm.c runtime/clack_wasm.h runtime/clack_wasm_tasks.h $(PREFIX)/share/clack/runtime/

clean:
	rm -rf build tests/tmp bench/tmp
