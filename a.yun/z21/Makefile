CC = cc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -O2

.PHONY: all run clean

all: z21

z21: z21.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ z21.c $(LDLIBS)

run: z21
	./z21 $(ARGS)

clean:
	rm -f z21 z21.exe *.o
