LDLIBS = -lsocket -lnsl -lrt

all: server client

server: server.c
	gcc -Wall -Wextra server.c -o server $(LDLIBS)

client: client.c
	gcc -Wall -Wextra client.c -o client $(LDLIBS)

clean:
	rm -f server client task32.sock

.PHONY: all clean
