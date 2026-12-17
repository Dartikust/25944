CC = cc
CPPFLAGS = -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D__EXTENSIONS__
CFLAGS = -O
COMMON = ../task30/common.c
HEADER = ../task30/common.h
CLIENT = ../task30/client.c

all: server client

server: server.c $(COMMON) $(HEADER)
	libs=; if [ "$$(uname -s)" = SunOS ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) server.c $(COMMON) -o server $$libs $(LDLIBS)

client: $(CLIENT) $(COMMON) $(HEADER)
	libs=; if [ "$$(uname -s)" = SunOS ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(CLIENT) $(COMMON) -o client $$libs $(LDLIBS)

clean:
	rm -f server client
