CC = gcc
CFLAGS = -std=gnu99 -Wall -Wextra -g

all: server client

server: server.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

client: client.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f server client
	rm -rf server.dSYM client.dSYM

.PHONY: all clean
