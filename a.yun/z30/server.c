#define _POSIX_C_SOURCE 200809L
#include "server_socket.h"

static int receive_text(int client)
{
    unsigned char buffer[BUFFER_SIZE];
    for (;;) {
        ssize_t count = read_retry(client, buffer, sizeof buffer);
        if (count == 0)
            return 0;
        if (count == -1) {
            perror("read socket");
            return 1;
        }
        if (print_uppercase(buffer, (size_t)count) == -1)
            return 1;
    }
}

int main(int argc, char **argv)
{
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [socket-path]\n", argv[0]);
        return 1;
    }

    int listener = open_listener(argc == 2 ? argv[1] : SOCKET_PATH, 1);
    if (listener == -1)
        return 1;
    int client = accept_retry(listener);
    if (client == -1) {
        perror("accept");
        close(listener);
        return 1;
    }
    close(listener);

    int status = receive_text(client);
    close(client);
    return status;
}
