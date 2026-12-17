all: server client

server: server.c
	gcc -Wall -Wextra server.c -o server -lsocket -lnsl

client: client.c
	gcc -Wall -Wextra client.c -o client -lsocket -lnsl

clean:
	rm -f server client task30.sock

.PHONY: all clean
	