CC = cc
CFLAGS = -O2

all: server client

server: server.c
	$(CC) $(CFLAGS) server.c -o server

client: client.c demo.h
	$(CC) $(CFLAGS) client.c -o client

clean:
	rm -f server client

.PHONY: all clean
