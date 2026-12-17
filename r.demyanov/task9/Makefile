CC = gcc
CFLAGS = -std=gnu99 -Wall -Wextra -g

main: main.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f main
	rm -rf main.dSYM

.PHONY: clean
