CC?= /usr/bin/gcc
CFLAGS=-std=gnu99 -g -O2 -Wall -Wextra -Wmissing-prototypes

.PHONY: clean test

minilisp: minilisp.c

clean:
	rm -f minilisp *~

test: minilisp
	@./test.sh
