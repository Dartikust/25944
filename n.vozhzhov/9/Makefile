CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11

all: d_proc

d_proc: d_proc.c
	$(CC) $(CFLAGS) d_proc.c -o d_proc

clean:
	rm -f d_proc

.PHONY: all clean