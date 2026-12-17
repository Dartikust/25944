#define _POSIX_C_SOURCE 200809L
#include <stdio.h>

#include "socket_io.h"

static int send_input(int fd)
{
    unsigned char buffer[BUFFER_SIZE];
    for (;;) {
        ssize_t count = read_retry(STDIN_FILENO, buffer, sizeof buffer);
        if (count == 0)
            return 0;
        if (count == -1) {
            perror("read stdin");
            return 1;
        }
        if (write_all(fd, buffer, (size_t)count) == -1) {
            perror("write socket");
            return 1;
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [socket-path]\n", argv[0]);
        return 1;
    }

    struct sockaddr_un address;
    const char *path = argc == 2 ? argv[1] : SOCKET_PATH;
    if (socket_address(&address, path) == -1) {
        perror("socket path");
        return 1;
    }
    if (ignore_sigpipe() == -1) {
        perror("sigaction");
        return 1;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }
    if (connect(fd, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect");
        close(fd);
        return 1;
    }
    int status = send_input(fd);
    close(fd);
    return status;
}
