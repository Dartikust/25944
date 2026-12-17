SOCKET_LIBS = -lsocket -lnsl -lrt

all: server client

server: server.c
	gcc -Wall -Wextra server.c -o server $(SOCKET_LIBS)

client: client.c
	gcc -Wall -Wextra client.c -o client $(SOCKET_LIBS)
