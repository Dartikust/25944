#include "socket_io.h"

#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static const char *socketPath = NULL;

static void stopServer(int number)
{
    if (socketPath != NULL)
        unlink(socketPath);

    _exit(128 + number);
}

static int receiveText(int connection)
{
    unsigned char buffer[4096];

    for (;;) {
        ssize_t count = read(connection, buffer, sizeof(buffer));

        if (count == 0)
            return EXIT_SUCCESS;

        if (count < 0) {
            if (errno == EINTR)
                continue;

            perror("read socket");
            return EXIT_FAILURE;
        }

        for (ssize_t i = 0; i < count; i++)
            buffer[i] = (unsigned char)toupper(buffer[i]);

        if (writeAll(STDOUT_FILENO, buffer, (size_t)count) == -1) {
            perror("write stdout");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    if (argc > 2) {
        fprintf(stderr, "usage: %s [socket_path]\n", argv[0]);
        return EXIT_FAILURE;
    }

    socketPath = argc == 2 ? argv[1] : DEFAULT_SOCKET;

    struct sockaddr_un address;

    if (makeAddress(&address, socketPath) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);

    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (bind(listener, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        close(listener);
        return EXIT_FAILURE;
    }

    struct sigaction action = {0};
    action.sa_handler = stopServer;
    sigemptyset(&action.sa_mask);

    int status = EXIT_FAILURE;

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal handler");
    } else if (listen(listener, 1) == -1) {
        perror("listen");
    } else {
        fprintf(stderr, "waiting: %s\n", socketPath);

        int connection;

        do {
            connection = accept(listener, NULL, NULL);
        } while (connection == -1 && errno == EINTR);

        if (connection == -1) {
            perror("accept");
        } else {
            status = receiveText(connection);
            close(connection);
        }
    }

    close(listener);

    if (unlink(socketPath) == -1) {
        perror("unlink socket");
        return EXIT_FAILURE;
    }

    return status;
}
