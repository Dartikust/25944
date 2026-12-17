#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task31.sock"
#define MAX_CLIENTS 64
#define SIZE 64

static volatile sig_atomic_t stopping = 0;
static volatile sig_atomic_t wake_fd = -1;

static void stop_server(int signo)
{
    int saved_errno = errno;
    (void)signo;
    stopping = 1;
    if (wake_fd != -1)
        write(wake_fd, "x", 1);
    errno = saved_errno;
}

static int nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static int message_size(const char *buf, int len)
{
    int i;
    for (i = 0; i < len; i++)
        if (buf[i] == '\n')
            return i + 1;

    if (len == SIZE)
        return len;

    return 0;
}

int main(int argc, char *argv[])
{
    struct sockaddr_un addr;
    struct pollfd fds[MAX_CLIENTS + 2];
    struct sigaction action;
    char buf[MAX_CLIENTS + 2][SIZE];
    int len[MAX_CLIENTS + 2] = {0};
    struct timespec start, end;
    int started = 0, limit = 0, accepted = 0, active = 0;
    int listener, wake[2], i, j, next = 2, first;
    int timeout, count, fd, closed, k, pos, result = EXIT_SUCCESS;
    ssize_t n;
    double elapsed = 0.0;
    char *tail;
    long value;

    if (argc == 2) {
        value = strtol(argv[1], &tail, 10);
        if (*tail == '\0' && tail != argv[1] &&
            value > 0 && value <= 1000000)
            limit = (int)value;
        else
            return EXIT_FAILURE;
    } else if (argc != 1) {
        return EXIT_FAILURE;
    }

    if (pipe(wake) == -1 || nonblock(wake[0]) == -1 ||
        nonblock(wake[1]) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    wake_fd = wake[1];
    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);
    action.sa_handler = stop_server;

    if (sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }
    signal(SIGPIPE, SIG_IGN);

    listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SOCKET_PATH);

    if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(listener);
        return EXIT_FAILURE;
    }

    if (listen(listener, MAX_CLIENTS) == -1 || nonblock(listener) == -1) {
        perror("listen");
        close(listener);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    for (i = 0; i < MAX_CLIENTS + 2; i++) {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
    }
    fds[0].fd = listener;
    fds[1].fd = wake[0];

    while (!stopping && !(limit && accepted >= limit && active == 0)) {
        timeout = -1;

        /* Do not block if a complete message is already buffered. */
        for (i = 2; i < MAX_CLIENTS + 2; i++)
            if (fds[i].fd != -1 && message_size(buf[i], len[i]))
                timeout = 0;

        if (poll(fds, MAX_CLIENTS + 2, timeout) == -1) {
            if (errno == EINTR)
                continue;
            perror("poll");
            result = EXIT_FAILURE;
            break;
        }

        if (stopping || (fds[1].revents & POLLIN))
            break;

        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            result = EXIT_FAILURE;
            break;
        }

        if (fds[0].revents & POLLIN) {
            fd = accept(listener, NULL, NULL);

            if (fd >= 0) {
                for (i = 2; i < MAX_CLIENTS + 2; i++)
                    if (fds[i].fd == -1)
                        break;

                if (i == MAX_CLIENTS + 2 || nonblock(fd) == -1) {
                    close(fd);
                } else {
                    fds[i].fd = fd;
                    fds[i].revents = 0;
                    len[i] = 0;
                    active++;
                    accepted++;
                    if (limit && accepted == limit)
                        fds[0].fd = -1;
                }
            } else if (errno != EAGAIN && errno != EWOULDBLOCK &&
                       errno != EINTR) {
                perror("accept");
                result = EXIT_FAILURE;
                break;
            }
        }

        /* One message per ready client, starting after the previous one. */
        first = next;
        for (j = 0; j < MAX_CLIENTS; j++) {
            i = 2 + (first - 2 + j) % MAX_CLIENTS;

            if (fds[i].fd == -1)
                continue;

            count = message_size(buf[i], len[i]);

            closed = 0;
            if (!count && fds[i].revents) {
                n = read(fds[i].fd, buf[i] + len[i], SIZE - len[i]);

                if (n > 0) {
                    if (!started) {
                        if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
                            perror("clock_gettime");
                            result = EXIT_FAILURE;
                            goto done;
                        }
                        end = start;
                        started = 1;
                    }
                    /* Filter and uppercase just the new bytes. */
                    pos = len[i];
                    for (k = 0; k < n; k++) {
                        unsigned char ch = buf[i][len[i] + k];
                        if (isprint(ch) || ch == '\n')
                            buf[i][pos++] = (char)toupper(ch);
                    }
                    len[i] = pos;
                } else if (n == 0 ||
                           (errno != EINTR && errno != EAGAIN &&
                            errno != EWOULDBLOCK)) {
                    if (n < 0)
                        perror("read");
                    closed = 1;
                }

                count = closed ? len[i] : message_size(buf[i], len[i]);
            }

            if (count) {
                if (fwrite(buf[i], 1, count, stdout) != (size_t)count ||
                    (closed && buf[i][count - 1] != '\n' &&
                     putchar('\n') == EOF) || fflush(stdout) == EOF) {
                    perror("stdout");
                    result = EXIT_FAILURE;
                    goto done;
                }

                len[i] -= count;
                memmove(buf[i], buf[i] + count, len[i]);
                next = 2 + (i - 1) % MAX_CLIENTS;
            }

            if (closed) {
                close(fds[i].fd);
                fds[i].fd = -1;
                if (--active == 0 && started)
                    clock_gettime(CLOCK_MONOTONIC, &end);
            }
        }
    }

done:
    if (started) {
        if (active)
            clock_gettime(CLOCK_MONOTONIC, &end);
        elapsed = (end.tv_sec - start.tv_sec) +
                  (end.tv_nsec - start.tv_nsec) / 1000000000.0;
    }

    for (i = 2; i < MAX_CLIENTS + 2; i++)
        if (fds[i].fd != -1)
            close(fds[i].fd);

    close(listener);
    unlink(SOCKET_PATH);
    wake_fd = -1;
    close(wake[0]);
    close(wake[1]);

    printf("Lab31 (poll) elapsed time: %.6f s\n", elapsed);
    return result;
}