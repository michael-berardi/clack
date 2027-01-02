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
	@# Never into the file that is there: macOS ends a program whose signed file was written over (exit 137).
	cp build/clack $(PREFIX)/bin/.clack.$$$$ && mv -f $(PREFIX)/bin/.clack.$$$$ $(PREFIX)/bin/clack || { rm -f $(PREFIX)/bin/.clack.$$$$; exit 1; }
	if [ -f build/clack-host ]; then cp build/clack-host $(PREFIX)/bin/.clack-host.$$$$ && mv -f $(PREFIX)/bin/.clack-host.$$$$ $(PREFIX)/bin/clack-host || { rm -f $(PREFIX)/bin/.clack-host.$$$$; exit 1; }; fi
	for f in runtime/clack_*; do to=$(PREFIX)/share/clack/runtime; cp $$f $$to/.new.$$$$ && mv -f $$to/.new.$$$$ $$to/$${f##*/} || { rm -f $$to/.new.$$$$; exit 1; }; done

clean:
	rm -rf build tests/tmp bench/tmp
