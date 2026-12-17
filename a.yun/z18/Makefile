CC = cc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -O2

.PHONY: all run clean

all: z18

z18: z18.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ z18.c $(LDLIBS)

run: z18
	./z18 $(ARGS)

clean:
	rm -f z18 z18.exe *.o
