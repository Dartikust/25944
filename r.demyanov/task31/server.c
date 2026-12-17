#if defined(__sun)
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include <poll.h>
#define SOCKET_PATH "./task31.sock"
enum { MAX_CLIENTS = 64, BUFFER_SIZE = 256, OUTPUT_SLICE = 16 };

struct timing {
    bool running;
    struct timespec start;
};

static int start_timing(struct timing *timing)
{
    if (!timing->running) {
        if (clock_gettime(CLOCK_MONOTONIC, &timing->start) == -1) {
            perror("clock_gettime");
            return -1;
        }
        timing->running = true;
    }
    return 0;
}

static int finish_timing(struct timing *timing)
{
    if (fflush(stdout) == EOF) {
        perror("flush stdout");
        return -1;
    }
    struct timespec end;
    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
        perror("clock_gettime");
        return -1;
    }
    double ms = (end.tv_sec - timing->start.tv_sec) * 1000.0
              + (end.tv_nsec - timing->start.tv_nsec) / 1000000.0;
    fprintf(stderr, "poll elapsed: %.3f ms\n", ms);
    timing->running = false;
    return 0;
}

static void remove_socket_and_exit(int signo)
{
    unlink(SOCKET_PATH);
    _exit(128 + signo);
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

struct output_chunk {
    unsigned char data[BUFFER_SIZE];
    size_t length;
};

static int receive_chunk(int *fd, struct output_chunk *chunk,
                         struct timing *timing, bool benchmark)
{
    ssize_t count = read(*fd, chunk->data, sizeof chunk->data);
    if (count < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return 0;
        }
        perror("read client");
    }
    if (count <= 0) {
        fprintf(stderr, "Client %d disconnected\n", *fd);
        close(*fd);
        *fd = -1;
        return 0;
    }

    if (start_timing(timing) == -1) {
        return -1;
    }
    for (ssize_t i = 0; i < count; ++i) {
        chunk->data[i] = (unsigned char)toupper(chunk->data[i]);
    }
    if (benchmark) {
        if (fwrite(chunk->data, 1, (size_t)count, stdout) != (size_t)count) {
            perror("write stdout");
            return -1;
        }
    } else {
        chunk->length = (size_t)count;
    }
    return 0;
}

static int print_chunks(const struct output_chunk *chunks, size_t count)
{
    if (count == 0) {
        return 0;
    }

    /* Give each ready client a slice before returning to the first one. */
    for (size_t offset = 0; offset < BUFFER_SIZE; offset += OUTPUT_SLICE) {
        bool wrote = false;
        for (size_t i = 0; i < count; ++i) {
            if (chunks[i].length > offset) {
                size_t length = chunks[i].length - offset;
                if (length > OUTPUT_SLICE) {
                    length = OUTPUT_SLICE;
                }
                if (fwrite(chunks[i].data + offset, 1, length, stdout) != length) {
                    perror("write stdout");
                    return -1;
                }
                wrote = true;
            }
        }
        if (!wrote) {
            break;
        }
    }
    if (fflush(stdout) == EOF) {
        perror("flush stdout");
        return -1;
    }
    return 0;
}

static int accept_client(int listener, int *slot)
{
    int fd;
    do {
        fd = accept(listener, NULL, NULL);
    } while (fd == -1 && errno == EINTR);
    if (fd == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        perror("accept");
        return -1;
    }

    if (slot == NULL) {
        fputs("Client limit reached\n", stderr);
        close(fd);
    } else if (set_nonblocking(fd) == -1) {
        perror("configure client socket");
        close(fd);
        return -1;
    } else {
        *slot = fd;
        fprintf(stderr, "Client %d connected\n", fd);
    }
    return 1;
}

static int serve_clients(int listener, bool benchmark)
{
    struct pollfd sockets[MAX_CLIENTS + 1];
    sockets[0] = (struct pollfd){.fd = listener, .events = POLLIN};
    for (int i = 1; i <= MAX_CLIENTS; ++i) {
        sockets[i] = (struct pollfd){.fd = -1, .events = POLLIN};
    }

    struct output_chunk chunks[MAX_CLIENTS];
    struct timing timing = {0};
    for (;;) {
        int ready = poll(sockets, MAX_CLIENTS + 1, -1);
        if (ready == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            return EXIT_FAILURE;
        }
        if (sockets[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fputs("Listener stopped working\n", stderr);
            return EXIT_FAILURE;
        }

        int *free_slot = NULL;
        bool busy = false;
        size_t count = 0;
        for (int i = 1; i <= MAX_CLIENTS; ++i) {
            if (sockets[i].revents != 0) {
                chunks[count].length = 0;
                if (receive_chunk(&sockets[i].fd, &chunks[count], &timing, benchmark) == -1) {
                    return EXIT_FAILURE;
                }
                if (chunks[count].length != 0) {
                    ++count;
                }
            }
            busy |= sockets[i].fd != -1;
            if (free_slot == NULL && sockets[i].fd == -1) {
                free_slot = &sockets[i].fd;
            }
        }
        if (print_chunks(chunks, count) == -1) {
            return EXIT_FAILURE;
        }
        if (sockets[0].revents & POLLIN) {
            if (accept_client(listener, free_slot) == -1) {
                return EXIT_FAILURE;
            }
            busy |= free_slot != NULL && *free_slot != -1;
        }
        if (timing.running && !busy && finish_timing(&timing) == -1) {
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char **argv)
{
    bool benchmark = argc == 2 && strcmp(argv[1], "--benchmark") == 0;
    if (argc != 1 && !benchmark) {
        fprintf(stderr, "Usage: %s [--benchmark]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = SOCKET_PATH
    };
    sigset_t blocked, original_mask;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &blocked, &original_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }
    struct sigaction action = {.sa_handler = remove_socket_and_exit};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("configure signals");
        return EXIT_FAILURE;
    }

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }
    if (set_nonblocking(listener) == -1) {
        perror("configure listener");
        close(listener);
        return EXIT_FAILURE;
    }

    mode_t mask = umask(0077);
    int bound = bind(listener, (const struct sockaddr *)&address, sizeof address);
    int bind_error = errno;
    umask(mask);
    if (bound == -1) {
        errno = bind_error;
        perror("bind " SOCKET_PATH);
        close(listener);
        return EXIT_FAILURE;
    }

    int result = EXIT_FAILURE;
    if (listen(listener, MAX_CLIENTS) == -1) {
        perror("listen");
    } else {
        if (sigprocmask(SIG_SETMASK, &original_mask, NULL) == -1) {
            perror("sigprocmask");
        } else {
            fputs("Server ready (poll)\n", stderr);
            result = serve_clients(listener, benchmark);
        }
    }
    sigprocmask(SIG_BLOCK, &blocked, NULL);
    close(listener);
    if (unlink(SOCKET_PATH) == -1) {
        perror("unlink " SOCKET_PATH);
        return EXIT_FAILURE;
    }
    return result;
}
