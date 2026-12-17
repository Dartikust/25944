#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "msocket.h"

static int connect_server(const struct sockaddr_un *address, int demo)
{
    for (int attempt = 0; ; attempt++) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        int error;

        if (fd == -1)
            return -1;
        if (connect(fd, (const struct sockaddr *)address, sizeof(*address)) == 0)
            return fd;

        error = errno;
        close(fd);
        if (!demo || attempt == 200 ||
            (error != ENOENT && error != ECONNREFUSED && error != EINTR)) {
            errno = error;
            return -1;
        }
        (void)poll(NULL, 0, 10);
    }
}

static int send_demo(int fd, unsigned char id)
{
    static const char digits[]  = "01234567890123456789";       
    static const char letters[] = "abcdefghijklmnopqrstuvwxyz"; 
    const char *msg = (id == 1) ? digits : letters;
    size_t len = (id == 1) ? sizeof(digits) - 1 : sizeof(letters) - 1;

    if (write_all(fd, &id, sizeof(id)) == -1)
        return -1;

    for (int i = 0; i < 100; i++) {
        if (write_all(fd, msg, len) == -1)
            return -1;
    }
    return 0;
}

static size_t filter_input(char *buf, size_t len)
{
    size_t r = 0;
    size_t w = 0;

    while (r < len) {
        unsigned char c = (unsigned char)buf[r];

        if (c == 27) {
            r++;
            if (r < len && buf[r] == '[') {
                r++;
                while (r < len && ((unsigned char)buf[r] < 0x40 || (unsigned char)buf[r] > 0x7E))
                    r++;
                if (r < len)
                    r++;
            } else if (r < len && buf[r] == 'O') {
                r += (r + 1 < len) ? 2 : 1;
            }
            continue;
        }

        if (c == '\n' || (c >= 32 && c != 127)) {
            buf[w++] = (char)c;
        }
        r++;
    }
    return w;
}

static int send_input(int fd)
{
    char buffer[256];

    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0) {
            perror("read stdin");
            return EXIT_FAILURE;
        }
        if (count == 0)
            return EXIT_SUCCESS;

        size_t clean_len = filter_input(buffer, (size_t)count);
        if (clean_len > 0 && write_all(fd, buffer, clean_len) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    const char *name = strrchr(argv[0], '/');
    unsigned char id = 0;
    int fd;
    int status;

    name = name == NULL ? argv[0] : name + 1;
    if (strcmp(name, "client1") == 0)
        id = 1;
    else if (strcmp(name, "client2") == 0)
        id = 2;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [socket-path]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (make_address(&address, argc == 2 ? argv[1] : SOCKET_PATH) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }
    fd = connect_server(&address, id != 0);
    if (fd == -1) {
        perror("connect");
        return EXIT_FAILURE;
    }

    if (id == 0) {
        status = send_input(fd);
    } else if (send_demo(fd, id) == -1) {
        perror("write socket");
        status = EXIT_FAILURE;
    } else {
        status = EXIT_SUCCESS;
    }
    close(fd);
    return status;
}
