CC = cc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -O2

.PHONY: all run clean

all: z17

z17: z17.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ z17.c $(LDLIBS)

run: z17
	./z17 $(ARGS)

clean:
	rm -f z17 z17.exe *.o
