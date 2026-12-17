#ifndef SERVER_SOCKET_H
#define SERVER_SOCKET_H

#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "socket_io.h"

static const char *bound_path;
static struct stat bound_socket;

static void remove_socket(void)
{
    struct stat current;
    if (bound_path != NULL && lstat(bound_path, &current) == 0 &&
        S_ISSOCK(current.st_mode) &&
        current.st_dev == bound_socket.st_dev &&
        current.st_ino == bound_socket.st_ino)
        unlink(bound_path);
}

static void stop_server(int number)
{
    remove_socket();
    _exit(128 + number);
}

static inline int open_listener(const char *path, int backlog)
{
    struct sockaddr_un address;
    if (socket_address(&address, path) == -1) {
        perror("socket path");
        return -1;
    }

    sigset_t stop_signals, previous_mask;
    sigemptyset(&stop_signals);
    sigaddset(&stop_signals, SIGHUP);
    sigaddset(&stop_signals, SIGINT);
    sigaddset(&stop_signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &stop_signals, &previous_mask) == -1) {
        perror("sigprocmask");
        return -1;
    }

    struct sigaction action = {0};
    action.sa_handler = stop_server;
    action.sa_mask = stop_signals;
    if (sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        ignore_sigpipe() == -1) {
        perror("sigaction");
        return -1;
    }
    if (atexit(remove_socket) != 0) {
        fputs("Cannot register socket cleanup\n", stderr);
        return -1;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }
    if (bind(fd, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("bind");
        close(fd);
        return -1;
    }
    if (lstat(path, &bound_socket) == -1) {
        perror("lstat socket");
        close(fd);
        return -1;
    }
    if (!S_ISSOCK(bound_socket.st_mode)) {
        fputs("Socket path changed during setup\n", stderr);
        close(fd);
        return -1;
    }
    bound_path = path;
    if (listen(fd, backlog) == -1) {
        perror("listen");
        close(fd);
        return -1;
    }
    if (sigprocmask(SIG_SETMASK, &previous_mask, NULL) == -1) {
        perror("sigprocmask");
        close(fd);
        return -1;
    }
    return fd;
}

static inline int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    return flags == -1 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static inline int would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}

static inline int accept_retry(int listener)
{
    int fd;
    do {
        fd = accept(listener, NULL, NULL);
    } while (fd == -1 && errno == EINTR);
    return fd;
}

static inline int server_options(int argc, char **argv, const char **path, int *limit)
{
    *limit = -1;
    int option;
    while ((option = getopt(argc, argv, "n:")) != -1) {
        if (option != 'n')
            goto usage;
        char *end;
        errno = 0;
        long count = strtol(optarg, &end, 10);
        if (errno != 0 || *end != '\0' || count < 1 || count > INT_MAX)
            goto usage;
        *limit = (int)count;
    }
    if (argc - optind > 1)
        goto usage;
    *path = optind < argc ? argv[optind] : SOCKET_PATH;
    return 0;

usage:
    fprintf(stderr, "Usage: %s [-n client-count] [socket-path]\n", argv[0]);
    return -1;
}

static inline void uppercase(unsigned char *buffer, size_t size)
{
    for (size_t i = 0; i < size; ++i)
        buffer[i] = (unsigned char)toupper(buffer[i]);
}

static inline int print_text(const unsigned char *buffer, size_t size)
{
    if (write_all(STDOUT_FILENO, buffer, size) == -1) {
        perror("write stdout");
        return -1;
    }
    return 0;
}

static inline int print_uppercase(unsigned char *buffer, size_t size)
{
    uppercase(buffer, size);
    return print_text(buffer, size);
}

#endif
