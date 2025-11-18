# Makefile for running tests
# This is not a good example of a Makefile. I don't recommend
# using this as a template for your own projects.

.PHONY: all test clean

CFLAGS = -Wall -Wextra -Werror -pthread -I.. -g

tests_source = $(wildcard *.c)
tests = $(tests_source:.c=)

all: test

clean:
	rm -rf $(tests) threads.o $(tests:=.dSYM)

test: $(tests)
	@for test in $(tests); do \
		echo "Running $$test..."; \
		./$$test || exit 1; \
	done
	@echo "All tests passed."

threads.o: ../threads.c ../threads.h
	$(CC) $(CFLAGS) -c ../threads.c -o threads.o

$(tests): %: %.c threads.o
	$(CC) -o $@ $(CPPFLAGS) $(CFLAGS) $< threads.o $(LDFLAGS)
