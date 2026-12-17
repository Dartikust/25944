CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11

all: comm crash

comm: comm.c
	$(CC) $(CFLAGS) comm.c -o comm

crash: crash.c
	$(CC) $(CFLAGS) crash.c -o crash

clean:
	rm -f comm crash

.PHONY: all clean