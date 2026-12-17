#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "socket_io.h"

enum { MAX_CLIENTS = 64, READ_SIZE = 256, OUTPUT_SLICE = 16 };

struct chunk {
    unsigned char data[READ_SIZE];
    size_t length;
};

static const char *socket_path;

static void stop_server(int signum)
{
    (void)unlink(socket_path);
    _exit(128 + signum);
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);

    if (flags == -1) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static int would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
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

static int accept_client(int listener, struct pollfd *slot)
{
    int client = accept(listener, NULL, NULL);

    if (client == -1) {
        if (errno == EINTR || would_block()) return 0;
        perror("accept");
        return -1;
    }
    if (set_nonblocking(client) == -1) {
        perror("fcntl client");
        close(client);
        return -1;
    }

    slot->fd = client;
    slot->events = POLLIN;
    slot->revents = 0;
    return 1;
}

static void read_client(struct pollfd *slot, int *client_id, struct chunk *chunk)
{
    ssize_t count = read(slot->fd, chunk->data, sizeof(chunk->data));

    if (count > 0) {
        if (*client_id == -1) {
            *client_id = demo_id(chunk->data[0]);
            if (*client_id != 0) {
                fprintf(stderr, "[poll] Клиент %d подключён, сокет %d.\n",
                        *client_id, slot->fd);
                count--;
                memmove(chunk->data, chunk->data + 1, (size_t)count);
            }
        }

        for (ssize_t i = 0; i < count; i++) {
            chunk->data[i] = (unsigned char)toupper(chunk->data[i]);
        }
        chunk->length = (size_t)count;
        return;
    }

    if (count < 0) {
        if (errno == EINTR) return;
        if (would_block() && !(slot->revents & (POLLHUP | POLLERR))) return;
        if (!would_block()) perror("read socket");
    }

    close(slot->fd);
    slot->fd = -1;
}

static int print_chunks(const struct chunk *chunks, size_t count)
{
    for (size_t offset = 0; offset < READ_SIZE; offset += OUTPUT_SLICE) {
        int wrote = 0;

        for (size_t i = 0; i < count; i++) {
            if (offset >= chunks[i].length) continue;

            size_t length = chunks[i].length - offset;
            if (length > OUTPUT_SLICE) length = OUTPUT_SLICE;
            if (write_all(STDOUT_FILENO, chunks[i].data + offset, length) == -1) {
                perror("write stdout");
                return -1;
            }
            wrote = 1;
        }
        if (!wrote) break;
    }
    return 0;
}

static int serve(int listener, int demo)
{
    struct pollfd fds[MAX_CLIENTS + 1];
    int client_ids[MAX_CLIENTS + 1];
    struct chunk chunks[MAX_CLIENTS];
    int accepted = 0;
    int finished = 0;
    int status = EXIT_SUCCESS;

    fds[0] = (struct pollfd){listener, POLLIN, 0};
    for (int i = 1; i <= MAX_CLIENTS; i++) {
        fds[i] = (struct pollfd){-1, POLLIN, 0};
        client_ids[i] = -1;
    }

    for (;;) {
        int free_slot = 0;
        size_t chunk_count = 0;

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1) {
                free_slot = i;
                break;
            }
        }
        fds[0].events = free_slot && (!demo || accepted < 2) ? POLLIN : 0;

        if (poll(fds, MAX_CLIENTS + 1, -1) == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            status = EXIT_FAILURE;
            break;
        }
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fprintf(stderr, "Ошибка слушающего сокета.\n");
            status = EXIT_FAILURE;
            break;
        }
        if (free_slot && (fds[0].revents & POLLIN)) {
            int result = accept_client(listener, &fds[free_slot]);

            if (result < 0) {
                status = EXIT_FAILURE;
                break;
            }
            if (result > 0) {
                client_ids[free_slot] = -1;
                if (demo) accepted++;
            }
        }

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1 || fds[i].revents == 0) continue;
            chunks[chunk_count].length = 0;
            read_client(&fds[i], &client_ids[i], &chunks[chunk_count]);
            if (chunks[chunk_count].length > 0) chunk_count++;
            if (demo && fds[i].fd == -1) finished++;
        }

        if (print_chunks(chunks, chunk_count) == -1) {
            status = EXIT_FAILURE;
            break;
        }
        if (demo && finished == 2) break;
    }

    for (int i = 1; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1) close(fds[i].fd);
    }
    return status;
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    int listener = -1;
    int status = EXIT_FAILURE;
    int bound = 0;
    int demo = argc > 1 && strcmp(argv[1], "--demo") == 0;
    int path_arg = demo ? 2 : 1;

    if (argc > path_arg + 1) {
        fprintf(stderr, "Использование: %s [--demo] [путь-к-сокету]\n", argv[0]);
        return EXIT_FAILURE;
    }

    socket_path = argc > path_arg ? argv[path_arg] : DEFAULT_SOCKET;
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

    if (set_nonblocking(listener) == -1) {
        perror("fcntl listener");
        goto cleanup;
    }
    if (listen(listener, MAX_CLIENTS) == -1) {
        perror("listen");
        goto cleanup;
    }

    fprintf(stderr, "Сервер ждёт клиентов: %s (Ctrl-C — выход).\n", socket_path);
    status = serve(listener, demo);

cleanup:
    if (listener != -1) close(listener);
    if (bound && unlink(socket_path) == -1 && errno != ENOENT) {
        perror("unlink socket");
        status = EXIT_FAILURE;
    }
    return status;
}
