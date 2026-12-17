#ifdef __sun
#define __EXTENSIONS__
#define _POSIX_PTHREAD_SEMANTICS
#else
#define _GNU_SOURCE
#endif

#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>

#ifdef __sun
#include <stropts.h>
#include <sys/ioctl.h>
#define IO_SIGNAL SIGPOLL
#else
#define IO_SIGNAL SIGIO
#endif

#include "client_output.h"

#define MAX_CLIENTS 64
#define BUF_SIZE 1024

struct client {
    int fd;
    struct client_output output;
};

static struct client clients[MAX_CLIENTS];
static unsigned long connection_count;

static bool enable_async_io(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1) {
        perror("fcntl F_GETFL");
        return false;
    }

#ifdef __sun
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl O_NONBLOCK");
        return false;
    }
    if (ioctl(fd, I_SETSIG, S_INPUT | S_RDNORM | S_HANGUP) == -1) {
        perror("ioctl I_SETSIG");
        return false;
    }
#else
    if (fcntl(fd, F_SETOWN, getpid()) == -1) {
        perror("fcntl F_SETOWN");
        return false;
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_ASYNC) == -1) {
        perror("fcntl O_ASYNC");
        return false;
    }
#endif
    return true;
}

static void close_client(struct client *client)
{
    finish_client_output(&client->output);
    close(client->fd);
    client->fd = -1;
}

static bool read_client(struct client *client)
{
    char buffer[BUF_SIZE];
    ssize_t count;

    do {
        count = read(client->fd, buffer, sizeof(buffer));
    } while (count < 0 && errno == EINTR);

    if (count > 0) {
        append_client_data(&client->output, buffer, (size_t)count);
        return true;
    }
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return false;
    }
    if (count < 0) {
        perror("read socket");
    }
    close_client(client);
    return false;
}

static void accept_clients(int listener)
{
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("accept");
            }
            return;
        }

        int slot = 0;
        while (slot < MAX_CLIENTS && clients[slot].fd != -1) {
            slot++;
        }
        if (slot == MAX_CLIENTS) {
            fprintf(stderr, "Max clients reached, rejecting connection\n");
            close(fd);
        } else if (enable_async_io(fd)) {
            clients[slot].fd = fd;
            clients[slot].output.number = ++connection_count;
        } else {
            close(fd);
        }
    }
}

static int serve(int listener, const sigset_t *signals)
{
    for (;;) {
        /* A single I/O signal can represent activity on several sockets. */
        bool read_data;
        do {
            accept_clients(listener);
            read_data = false;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].fd != -1 && read_client(&clients[i])) {
                    read_data = true;
                }
            }
        } while (read_data);

        int received;
        int error = sigwait(signals, &received);
        if (error != 0) {
            errno = error;
            perror("sigwait");
            return EXIT_FAILURE;
        }
        if (received != IO_SIGNAL) {
            return EXIT_SUCCESS;
        }
    }
}

int main(void)
{
    signal(SIGTTOU, SIG_IGN);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = -1;
    }

    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, IO_SIGNAL);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_un address;
    init_socket_address(&address);
    unlink(SOCKET_PATH);
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(listener);
        return EXIT_FAILURE;
    }

    int status = EXIT_FAILURE;
    if (listen(listener, 16) == -1) {
        perror("listen");
    } else if (enable_async_io(listener)) {
        fprintf(stderr, "Waiting for clients on %s (signal-driven I/O)\n", SOCKET_PATH);
        status = serve(listener, &signals);
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd != -1) {
            close_client(&clients[i]);
        }
    }
    close(listener);
    unlink(SOCKET_PATH);
    return status;
}
