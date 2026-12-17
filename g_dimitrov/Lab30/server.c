#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task30.sock"

static void stop_server(int signo)
{
    unlink(SOCKET_PATH);
    _exit(128 + signo);
}

int main(void)
{
    int server_fd, client_fd;
    struct sockaddr_un address;
    unsigned char text[256];
    ssize_t n, i;
    int result = EXIT_SUCCESS;
    struct sigaction action;
    sigset_t blocked, old_mask;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGHUP);

    if (sigprocmask(SIG_BLOCK, &blocked, &old_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_server;
    action.sa_mask = blocked;

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
        perror("signal setup");
        close(server_fd);
        sigprocmask(SIG_BLOCK, &blocked, NULL);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 1) == -1) {
        perror("listen");
        close(server_fd);
        sigprocmask(SIG_BLOCK, &blocked, NULL);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    do {
        client_fd = accept(server_fd, NULL, NULL);
    } while (client_fd == -1 && errno == EINTR);

    close(server_fd);

    if (client_fd == -1) {
        perror("accept");
        sigprocmask(SIG_BLOCK, &blocked, NULL);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    while (1) {
        n = read(client_fd, text, sizeof(text));

        if (n == 0)
            break;

        if (n == -1) {
            if (errno == EINTR)
                continue;

            perror("read");
            result = EXIT_FAILURE;
            break;
        }

        for (i = 0; i < n; i++)
            text[i] = (unsigned char)toupper(text[i]);

        if (fwrite(text, 1, (size_t)n, stdout) != (size_t)n ||
            fflush(stdout) == EOF) {
            perror("stdout");
            result = EXIT_FAILURE;
            break;
        }
    }

    close(client_fd);
    sigprocmask(SIG_BLOCK, &blocked, NULL);
    unlink(SOCKET_PATH);

    return result;
}