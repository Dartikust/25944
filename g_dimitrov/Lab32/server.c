#define _POSIX_C_SOURCE 200112L
#define __EXTENSIONS__ 1
#define _DEFAULT_SOURCE 1

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task32.sock"
#define MAX_CLIENTS 64
#define SIZE 64

#ifdef __sun
#define ASYNC_FLAG FASYNC
#else
#define ASYNC_FLAG O_ASYNC
#endif

static void notify(int signo)
{
    (void)signo;
}

static int enable_async(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETOWN, getpid()) == -1)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK | ASYNC_FLAG);
}

static int stop_pending(void)
{
    sigset_t pending;

    if (sigpending(&pending) == -1)
        return 1;

    return sigismember(&pending, SIGTERM) ||
           sigismember(&pending, SIGINT) ||
           sigismember(&pending, SIGHUP) ||
           sigismember(&pending, SIGQUIT) ||
           sigismember(&pending, SIGPIPE);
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
    int fds[MAX_CLIENTS];
    sigset_t signals;
    struct sigaction action;
    char buf[MAX_CLIENTS][SIZE];
    int len[MAX_CLIENTS] = {0};
    struct timespec start, end;
    int started = 0, limit = 0, accepted = 0, active = 0;
    int listener, i, j, next = 0, first;
    int progress, signo, error, count, fd, closed, k, pos;
    int result = EXIT_SUCCESS;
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

    sigemptyset(&signals);
    sigaddset(&signals, SIGIO);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGHUP);
    sigaddset(&signals, SIGQUIT);
    sigaddset(&signals, SIGPIPE);

    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof(action));
    action.sa_mask = signals;
    action.sa_handler = notify;

    if (sigaction(SIGIO, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1 ||
        sigaction(SIGPIPE, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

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

    if (listen(listener, MAX_CLIENTS) == -1 || enable_async(listener) == -1) {
        perror("listen");
        close(listener);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    for (i = 0; i < MAX_CLIENTS; i++)
        fds[i] = -1;

    while (!stop_pending() && !(limit && accepted >= limit && active == 0)) {
        progress = 0;

        if (!limit || accepted < limit) {
            fd = accept(listener, NULL, NULL);

            if (fd >= 0) {
                progress = 1;
                for (i = 0; i < MAX_CLIENTS; i++)
                    if (fds[i] == -1)
                        break;

                if (i == MAX_CLIENTS || enable_async(fd) == -1) {
                    close(fd);
                } else {
                    fds[i] = fd;
                    len[i] = 0;
                    active++;
                    accepted++;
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
            i = (first + j) % MAX_CLIENTS;

            if (fds[i] == -1)
                continue;

            count = message_size(buf[i], len[i]);

            closed = 0;
            if (!count) {
                n = read(fds[i], buf[i] + len[i], SIZE - len[i]);

                if (n > 0) {
                    progress = 1;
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
                    progress = 1;
                }

                count = closed ? len[i] : message_size(buf[i], len[i]);
            }

            if (count) {
                progress = 1;
                if (fwrite(buf[i], 1, count, stdout) != (size_t)count ||
                    (closed && buf[i][count - 1] != '\n' &&
                     putchar('\n') == EOF) || fflush(stdout) == EOF) {
                    perror("stdout");
                    result = EXIT_FAILURE;
                    goto done;
                }

                len[i] -= count;
                memmove(buf[i], buf[i] + count, len[i]);
                next = (i + 1) % MAX_CLIENTS;
            }

            if (closed) {
                close(fds[i]);
                fds[i] = -1;
                if (--active == 0 && started)
                    clock_gettime(CLOCK_MONOTONIC, &end);
            }
        }

        /* A signal can cover several events, so drain all available work
           before going back to sleep. */
        if (!progress && !(limit && accepted >= limit && active == 0)) {
            error = sigwait(&signals, &signo);
            if (error != 0) {
                fprintf(stderr, "sigwait: %s\n", strerror(error));
                result = EXIT_FAILURE;
                break;
            }
            if (signo != SIGIO)
                break;
        }
    }

done:
    if (started) {
        if (active)
            clock_gettime(CLOCK_MONOTONIC, &end);
        elapsed = (end.tv_sec - start.tv_sec) +
                  (end.tv_nsec - start.tv_nsec) / 1000000000.0;
    }

    for (i = 0; i < MAX_CLIENTS; i++)
        if (fds[i] != -1)
            close(fds[i]);

    close(listener);
    unlink(SOCKET_PATH);

    printf("Lab32 (SIGIO) elapsed time: %.6f s\n", elapsed);
    return result;
}