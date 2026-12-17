CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
THREAD_FLAGS = -pthread
LDLIBS = `case "$$(uname -s)" in SunOS) printf '%s' '-lsocket -lnsl -lrt';; Linux) printf '%s' '-lrt';; esac`

.PHONY: all run demo clean

all: server client client1 client2

server: server.c socket_io.h
	@$(CC) $(CFLAGS) $(THREAD_FLAGS) server.c -o $@ $(LDLIBS)

client: client.c socket_io.h terminal_input.h
	@$(CC) $(CFLAGS) client.c -o $@ $(LDLIBS)

client1 client2: client
	@cp client $@

run: all
	@./demo.sh

demo: run

clean:
	@rm -f server client client1 client2 task32.sock
