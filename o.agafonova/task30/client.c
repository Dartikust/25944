#define _POSIX_C_SOURCE 200809L

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "socket_io.h"
#include "terminal_input.h"

static int connect_server(const struct sockaddr_un *address)
{
    for (int attempt = 0; attempt <= 20; attempt++) {
        int connection = socket(AF_UNIX, SOCK_STREAM, 0);
        int error;

        if (connection == -1) return -1;
        if (connect(connection, (const struct sockaddr *)address,
                    sizeof(*address)) == 0) {
            return connection;
        }

        error = errno;
        close(connection);
        if (attempt == 20 || (error != ENOENT && error != ECONNREFUSED)) {
            errno = error;
            return -1;
        }
        (void)poll(NULL, 0, 100);
    }
    errno = ETIMEDOUT;
    return -1;
}

static int send_demo(int connection)
{
    static const char *const messages[] = {
        "local processes can talk\n",
        "unix sockets use file paths\n",
        "the kernel transfers the bytes\n",
        "the server accepts one client\n",
        "the client sends this text\n",
        "lowercase becomes uppercase\n",
        "partial writes are handled\n",
        "system errors are checked\n",
        "end of file closes the connection\n",
        "the demonstration is complete\n"
    };

    for (size_t i = 0; i < sizeof(messages) / sizeof(messages[0]); i++) {
        if (i > 0) (void)poll(NULL, 0, 150);
        if (write_all(connection, (const unsigned char *)messages[i],
                      strlen(messages[i])) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}

static int send_input(int connection)
{
    unsigned char buffer[4096];

    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (count == 0) return EXIT_SUCCESS;
        if (count < 0) {
            if (errno == EINTR) continue;
            perror("read stdin");
            return EXIT_FAILURE;
        }
        if (write_all(connection, buffer, (size_t)count) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    struct sigaction ignore = {0};
    const char *path;
    int connection;
    int status;
    int demo = argc > 1 && strcmp(argv[1], "--demo") == 0;
    int path_arg = demo ? 2 : 1;

    if (argc > path_arg + 1) {
        fprintf(stderr, "Использование: %s [--demo] [путь-к-сокету]\n", argv[0]);
        return EXIT_FAILURE;
    }

    path = argc > path_arg ? argv[path_arg] : DEFAULT_SOCKET;
    if (make_address(&address, path) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }

    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    if (sigaction(SIGPIPE, &ignore, NULL) == -1) {
        perror("sigaction SIGPIPE");
        return EXIT_FAILURE;
    }

    connection = connect_server(&address);
    if (connection == -1) {
        perror("connect");
        return EXIT_FAILURE;
    }

    status = demo ? send_demo(connection) : EXIT_SUCCESS;
    if (status == EXIT_SUCCESS) {
        status = isatty(STDIN_FILENO) ? send_terminal_input(connection) : send_input(connection);
    }

    close(connection);
    return status;
}
