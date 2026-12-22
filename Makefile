CC= /usr/bin/gcc
INDENT= indent
CFLAGS=-std=gnu99 -g -O2 -Wall -Wextra -Wmissing-prototypes -DSHORT_GIT=\"$(shell ./get-short-git.sh)\"

.PHONY: clean test indent

minilisp: minilisp.c | Makefile
	$(CC) $(CFLAGS) minilisp.c -lbacktrace -lunistring -ldl -o minilisp

clean:
	rm -f minilisp *~

indent:
	$(INDENT) minilisp.c

test: minilisp
	@./test.sh
