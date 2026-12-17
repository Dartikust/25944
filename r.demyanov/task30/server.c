#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define SOCKET_PATH "./task30.sock"

static void remove_socket_on_signal(int signal_number)
{
    unlink(SOCKET_PATH);
    _exit(128 + signal_number);
}

static int wait_for_input(int client)
{
    struct pollfd descriptor = {.fd = client, .events = POLLIN};
    int ready;
    do {
        ready = poll(&descriptor, 1, -1);
    } while (ready == -1 && errno == EINTR);
    return ready;
}

static int print_uppercase(int client, bool nonblocking)
{
    unsigned char buffer[4096];
    struct timespec start;
    bool received_data = false;

    if (nonblocking) {
        int flags = fcntl(client, F_GETFL);
        if (flags == -1 || fcntl(client, F_SETFL, flags | O_NONBLOCK) == -1) {
            perror("fcntl O_NONBLOCK");
            return EXIT_FAILURE;
        }
    }

    for (;;) {
        ssize_t count = read(client, buffer, sizeof buffer);
        if (count == 0) {
            break;
        }
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            if (nonblocking && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                if (wait_for_input(client) == -1) {
                    perror("poll");
                    return EXIT_FAILURE;
                }
                continue;
            }
            perror("read");
            return EXIT_FAILURE;
        }

        if (!received_data) {
            if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
                perror("clock_gettime");
                return EXIT_FAILURE;
            }
            received_data = true;
        }

        for (ssize_t i = 0; i < count; ++i) {
            buffer[i] = (unsigned char)toupper(buffer[i]);
        }
        if (fwrite(buffer, 1, (size_t)count, stdout) != (size_t)count) {
            perror("fwrite");
            return EXIT_FAILURE;
        }
    }

    if (fflush(stdout) == EOF) {
        perror("fflush");
        return EXIT_FAILURE;
    }

    double elapsed_ms = 0.0;
    if (received_data) {
        struct timespec end;
        if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
            perror("clock_gettime");
            return EXIT_FAILURE;
        }
        elapsed_ms = (end.tv_sec - start.tv_sec) * 1000.0
                   + (end.tv_nsec - start.tv_nsec) / 1000000.0;
    }
    fprintf(stderr, "%s elapsed: %.3f ms\n",
            nonblocking ? "Nonblocking (poll)" : "Blocking", elapsed_ms);
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    bool nonblocking = argc == 2 && strcmp(argv[1], "--nonblocking") == 0;
    if (argc != 1 && !nonblocking) {
        fprintf(stderr, "Usage: %s [--nonblocking]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = SOCKET_PATH
    };

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    sigset_t shutdown_signals;
    sigemptyset(&shutdown_signals);
    sigaddset(&shutdown_signals, SIGINT);
    sigaddset(&shutdown_signals, SIGTERM);
    sigset_t old_mask;

    if (sigprocmask(SIG_BLOCK, &shutdown_signals, &old_mask) == -1) {
        perror("sigprocmask");
        close(listener);
        return EXIT_FAILURE;
    }

    if (bind(listener, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("bind " SOCKET_PATH);
        close(listener);
        return EXIT_FAILURE;
    }

    struct sigaction action = {
        .sa_handler = remove_socket_on_signal,
        .sa_mask = shutdown_signals
    };
    int result = EXIT_FAILURE;
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
    } else if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
        perror("sigprocmask");
    } else if (listen(listener, 1) == -1) {
        perror("listen");
    } else {
        fputs("Server ready\n", stderr);
        int client;
        do {
            client = accept(listener, NULL, NULL);
        } while (client == -1 && errno == EINTR);

        if (client == -1) {
            perror("accept");
        } else {
            result = print_uppercase(client, nonblocking);
            close(client);
        }
    }

    if (sigprocmask(SIG_BLOCK, &shutdown_signals, NULL) == -1) {
        perror("sigprocmask");
        result = EXIT_FAILURE;
    }
    close(listener);
    if (unlink(SOCKET_PATH) == -1) {
        perror("unlink " SOCKET_PATH);
        return EXIT_FAILURE;
    }
    return result;
}
