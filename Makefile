CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Wpedantic -std=c11
LDLIBS += -lseccomp

.PHONY: all demo test namespaces clean
all: sandbox

sandbox: src/sandbox.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@

demo: sandbox
	bash scripts/demo.sh

test: sandbox
	bash scripts/test.sh

namespaces:
	bash scripts/namespace_demo.sh

clean:
	rm -f sandbox
