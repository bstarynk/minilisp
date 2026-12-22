CC= /usr/bin/gcc
CFLAGS=-std=gnu99 -g -O2 -Wall -Wextra -Wmissing-prototypes -DSHORT_GIT=\"$(shell ./get-short-git.sh)\"

.PHONY: clean test

minilisp: minilisp.c | Makefile
	$(CC) $(CFLAGS) minilisp.c -lbacktrace -lunistring -ldl -o minilisp

clean:
	rm -f minilisp *~

test: minilisp
	@./test.sh
