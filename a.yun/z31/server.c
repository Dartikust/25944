#define _POSIX_C_SOURCE 200809L
#include <poll.h>

#include "server_socket.h"

static int receive_ready(struct pollfd *client)
{
    unsigned char buffer[BUFFER_SIZE];
    ssize_t count = read_retry(client->fd, buffer, sizeof buffer);
    if (count > 0)
        return print_uppercase(buffer, (size_t)count);

    if (count == -1) {
        if (would_block()) {
            if (!(client->revents & (POLLERR | POLLHUP | POLLNVAL)))
                return 0;
        } else {
            perror("read socket");
        }
    }
    close(client->fd);
    client->fd = -1;
    return 1;
}

static int serve(int listener, int limit)
{
    struct pollfd sockets[MAX_CLIENTS + 1];
    sockets[0] = (struct pollfd){listener, POLLIN, 0};
    for (int i = 1; i <= MAX_CLIENTS; ++i)
        sockets[i] = (struct pollfd){-1, POLLIN, 0};

    int to_accept = limit;
    int to_finish = limit;
    while (to_finish != 0) {
        int free_slot = 0;
        for (int i = 1; i <= MAX_CLIENTS; ++i) {
            if (sockets[i].fd == -1) {
                free_slot = i;
                break;
            }
        }
        sockets[0].events = free_slot && to_accept != 0 ? POLLIN : 0;
        if (poll(sockets, MAX_CLIENTS + 1, -1) == -1) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return 1;
        }
        if (sockets[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fputs("Listening socket failed\n", stderr);
            return 1;
        }

        /* Process one block per ready connection so active clients share the loop. */
        for (int i = 1; i <= MAX_CLIENTS; ++i) {
            if (sockets[i].revents == 0)
                continue;
            int result = receive_ready(&sockets[i]);
            if (result == -1)
                return 1;
            if (result == 1 && to_finish > 0)
                --to_finish;
        }

        if (free_slot && (sockets[0].revents & POLLIN)) {
            int fd = accept_retry(listener);
            if (fd == -1) {
                if (would_block() || errno == ECONNABORTED)
                    continue;
                perror("accept");
                return 1;
            }
            if (set_nonblocking(fd) == -1) {
                perror("fcntl client");
                close(fd);
                return 1;
            }
            sockets[free_slot].fd = fd;
            if (to_accept > 0)
                --to_accept;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *path;
    int limit;
    if (server_options(argc, argv, &path, &limit) == -1)
        return 1;

    int listener = open_listener(path, MAX_CLIENTS);
    if (listener == -1)
        return 1;
    if (set_nonblocking(listener) == -1) {
        perror("fcntl listener");
        close(listener);
        return 1;
    }
    if (limit > 0)
        fputs("Listening\n", stderr);
    int status = serve(listener, limit);
    close(listener);
    return status;
}
