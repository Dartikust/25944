#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "socket_io.h"

static const char *socket_path;

static void stop_server(int signum)
{
    (void)unlink(socket_path);
    _exit(128 + signum);
}

static int install_signals(void)
{
    struct sigaction action = {0};
    struct sigaction ignore = {0};

    action.sa_handler = stop_server;
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    sigemptyset(&ignore.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGPIPE, &ignore, NULL) == -1) {
        return -1;
    }
    return 0;
}

static int print_uppercase(int client)
{
    unsigned char buffer[4096];

    for (;;) {
        ssize_t count = read(client, buffer, sizeof(buffer));

        if (count == 0) return EXIT_SUCCESS;
        if (count < 0) {
            if (errno == EINTR) continue;
            perror("read socket");
            return EXIT_FAILURE;
        }

        for (ssize_t i = 0; i < count; i++) {
            buffer[i] = (unsigned char)toupper(buffer[i]);
        }
        if (write_all(STDOUT_FILENO, buffer, (size_t)count) == -1) {
            perror("write stdout");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    int listener = -1;
    int client = -1;
    int status = EXIT_FAILURE;
    int bound = 0;

    if (argc > 2) {
        fprintf(stderr, "Использование: %s [путь-к-сокету]\n", argv[0]);
        return EXIT_FAILURE;
    }

    socket_path = argc == 2 ? argv[1] : DEFAULT_SOCKET;
    if (make_address(&address, socket_path) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }
    if (install_signals() == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        goto cleanup;
    }

    if (unlink(socket_path) == -1 && errno != ENOENT) {
        perror("unlink old socket");
        goto cleanup;
    }
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }
    bound = 1;

    if (listen(listener, 1) == -1) {
        perror("listen");
        goto cleanup;
    }

    fprintf(stderr, "Сервер ждёт клиента: %s\n", socket_path);
    do {
        client = accept(listener, NULL, NULL);
    } while (client == -1 && errno == EINTR);

    if (client == -1) {
        perror("accept");
        goto cleanup;
    }

    status = print_uppercase(client);

cleanup:
    if (client != -1) close(client);
    if (listener != -1) close(listener);
    if (bound && unlink(socket_path) == -1 && errno != ENOENT) {
        perror("unlink socket");
        status = EXIT_FAILURE;
    }
    return status;
}
