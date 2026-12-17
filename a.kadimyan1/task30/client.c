#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int write_all(int fd, const void *data, size_t size)
{
    const unsigned char *buf = data;
    while (size > 0) {
        ssize_t n = write(fd, buf, size);
        if (n == -1 && errno == EINTR)
            continue;
        if (n <= 0) {
            if (n == 0)
                errno = EIO;
            perror("write");
            return 1;
        }
        buf += n;
        size -= (size_t)n;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    struct sockaddr_un addr = {0};
    char buf[4096];
    ssize_t n;
    int fd, result = 0;
    const char *path;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [socket_path]\n", argv[0]);
        return 1;
    }
    path = (argc == 2) ? argv[1] : "s30";

    if (strlen(path) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "Path too long\n");
        return 1;
    }

    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, path);

    signal(SIGPIPE, SIG_IGN);

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(fd);
        return 1;
    }

    while ((n = read(STDIN_FILENO, buf, sizeof(buf))) > 0) {
        if (write_all(fd, buf, (size_t)n)) {
            result = 1;
            break;
        }
    }
    if (n == -1) {
        perror("read");
        result = 1;
    }

    close(fd);
    return result;
}