#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int send_all(int server, const char *buffer, size_t length)
{
    for (size_t offset = 0; offset < length;) {
        ssize_t sent = send(server, buffer + offset, length - offset, 0);
        if (sent == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("send");
            return EXIT_FAILURE;
        }
        offset += (size_t)sent;
    }
    return EXIT_SUCCESS;
}

static int send_line(int server)
{
    char buffer[4096];

    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof buffer);
        if (count == 0) {
            return EXIT_SUCCESS;
        }
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read stdin");
            return EXIT_FAILURE;
        }

        const char *newline = memchr(buffer, '\n', (size_t)count);
        if (newline != NULL) {
            return send_all(server, buffer, (size_t)(newline - buffer) + 1);
        }
        if (send_all(server, buffer, (size_t)count) != EXIT_SUCCESS) {
            return EXIT_FAILURE;
        }
    }
}

int main(void)
{
    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = "./task30.sock"
    };

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }

    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (connect(server, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect ./task30.sock");
        close(server);
        return EXIT_FAILURE;
    }

    int result = send_line(server);
    close(server);
    return result;
}
