CC = cc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -O2
LDLIBS = -lrt
SOCKET_PATH = -DSOCKET_PATH='"z32.sock"'
SHARED = ../z30

.PHONY: all clean

all: server client

server: server.c $(SHARED)/socket_io.h $(SHARED)/server_socket.h Makefile
	$(CC) $(CPPFLAGS) $(SOCKET_PATH) -I$(SHARED) $(CFLAGS) $(LDFLAGS) -o $@ server.c $(LDLIBS)

client: $(SHARED)/client.c $(SHARED)/socket_io.h Makefile
	$(CC) $(CPPFLAGS) $(SOCKET_PATH) $(CFLAGS) $(LDFLAGS) -o $@ $(SHARED)/client.c $(LDLIBS)

clean:
	rm -f server client server.exe client.exe *.o
