#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "./task31.sock"
#define MAX_CLIENTS 64
#define BUF_SIZE 1024
#define LINE_SIZE 1024

static volatile sig_atomic_t running = 1;

static char line_buf[MAX_CLIENTS + 1][LINE_SIZE];
static size_t line_len[MAX_CLIENTS + 1];

static void handle_sigint(int sig) {
    (void)sig;
    running = 0;
}

static void write_all(const char *buf, size_t len) {
    size_t written = 0;
    while (written < len) {
        ssize_t n = write(STDOUT_FILENO, buf + written, len - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("write stdout");
            break;
        }
        written += (size_t)n;
    }
}

static void flush_line(int idx) {
    if (line_len[idx] > 0) {
        write_all(line_buf[idx], line_len[idx]);
        line_len[idx] = 0;
    }
}

static void add_byte(int idx, char ch) {
    line_buf[idx][line_len[idx]++] = (char)toupper((unsigned char)ch);
    if (ch == '\n' || line_len[idx] == LINE_SIZE) {
        flush_line(idx);
    }
}

static void close_client(struct pollfd *p, int idx) {
    if (line_len[idx] > 0) {
        if (line_buf[idx][line_len[idx] - 1] != '\n') {
            line_buf[idx][line_len[idx]++] = '\n';
        }
        flush_line(idx);
    }
    close(p->fd);
    p->fd = -1;
}

int main(void) {
    signal(SIGTTOU, SIG_IGN);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, 16) == -1) {
        perror("listen");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    struct pollfd fds[MAX_CLIENTS + 1];
    fds[0].fd = listen_fd;
    fds[0].events = POLLIN;
    for (int i = 1; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
    }

    printf("Waiting for client: %s\n", SOCKET_PATH);
    fflush(stdout);

    char buf[BUF_SIZE];

    while (running) {
        int ready = poll(fds, MAX_CLIENTS + 1, -1);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            break;
        }

        if (fds[0].revents & POLLIN) {
            int client_fd = accept(listen_fd, NULL, NULL);
            if (client_fd >= 0) {
                bool placed = false;
                for (int i = 1; i <= MAX_CLIENTS; i++) {
                    if (fds[i].fd == -1) {
                        fds[i].fd = client_fd;
                        fds[i].events = POLLIN;
                        line_len[i] = 0;
                        placed = true;
                        break;
                    }
                }
                if (!placed) {
                    fprintf(stderr, "Max clients reached, rejecting connection\n");
                    close(client_fd);
                }
            } else if (errno != EINTR) {
                perror("accept");
            }
        }

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1) {
                continue;
            }
            if (fds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
                ssize_t n = read(fds[i].fd, buf, sizeof(buf));
                if (n > 0) {
                    for (ssize_t k = 0; k < n; k++) {
                        add_byte(i, buf[k]);
                    }
                } else {
                    if (n < 0 && errno == EINTR) {
                        continue;
                    }
                    close_client(&fds[i], i);
                }
            }
        }
    }

    for (int i = 1; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1) {
            close_client(&fds[i], i);
        }
    }
    close(listen_fd);
    unlink(SOCKET_PATH);
    return EXIT_SUCCESS;
}
