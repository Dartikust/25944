CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
LDLIBS = -lsocket -lnsl -lrt

all: server client client1 client2

server: server.c socket_io.h client_output.h
	$(CC) $(CFLAGS) -o server server.c $(LDLIBS)

client: client.c socket_io.h
	$(CC) $(CFLAGS) -o client client.c $(LDLIBS)

client1 client2: client
	cp client $@

demo: server client
	@bash demo.sh

clean:
	rm -f server client client1 client2
