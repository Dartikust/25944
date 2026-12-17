all: server client

server: server.c
	gcc -Wall -Wextra server.c -o server -lsocket -lnsl

client: client.c
	gcc -Wall -Wextra client.c -o client -lsocket -lnsl