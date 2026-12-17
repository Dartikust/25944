CC = gcc
CPPFLAGS = -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D__EXTENSIONS__
CFLAGS = -Wall -Wextra -pedantic -std=c11
COMMON = ./common.c
HEADER = ./common.h
CLIENT = ./client.c

all: server client

server: server.c $(COMMON) $(HEADER)
	libs=; if [ "$$(uname -s)" = SunOS ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) server.c $(COMMON) -o server $$libs

client: $(CLIENT) $(COMMON) $(HEADER)
	libs=; if [ "$$(uname -s)" = SunOS ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CLIENT) $(COMMON) -o client $$libs

clean:
	rm -f server client

.PHONY: all clean
