PROGRAMS = server client client1 client2

all: $(PROGRAMS)

server: server.c msocket.h Makefile
	gcc server.c -o server -lsocket -lnsl -lrt

client: client.c msocket.h Makefile
	gcc client.c -o client -lsocket -lnsl

client1 client2: client
	ln -sf client $@

clean:
	rm -f $(PROGRAMS) socket.sock
