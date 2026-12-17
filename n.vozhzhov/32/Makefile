CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=c99
LIBS = -lsocket -lnsl -lrt   # <--- Добавили -lrt

all: server client

server: server.c
	$(CC) $(CFLAGS) -o server server.c $(LIBS)

client: client.c
	$(CC) $(CFLAGS) -o client client.c $(LIBS)

clean:
	rm -f server client socket

.PHONY: all clean