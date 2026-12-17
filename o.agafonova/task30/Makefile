CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
LDLIBS = `if [ "$$(uname -s)" = SunOS ]; then printf '%s' '-lsocket -lnsl'; fi`

.PHONY: all run demo clean

all: server client

server: server.c socket_io.h
	@$(CC) $(CFLAGS) server.c -o $@ $(LDLIBS)

client: client.c socket_io.h terminal_input.h
	@$(CC) $(CFLAGS) client.c -o $@ $(LDLIBS)

run: all
	@./run.sh

demo: all
	@./demo.sh

clean:
	@rm -f server client task30.sock
