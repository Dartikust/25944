CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11

all: lower

lower: lower.c
	$(CC) $(CFLAGS) lower.c -o lower

clean:
	rm -f lower

.PHONY: all clean