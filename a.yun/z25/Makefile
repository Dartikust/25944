CC = cc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -O2

.PHONY: all run clean

all: z25

z25: z25.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ z25.c $(LDLIBS)

run: z25
	./z25 $(ARGS)

clean:
	rm -f z25 z25.exe *.o
