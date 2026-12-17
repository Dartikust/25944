#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int write_all(int fd, const char *text, size_t length)
{
    size_t sent = 0;
    ssize_t n;

    while (sent < length) {
        n = write(fd, text + sent, length - sent);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        sent += (size_t)n;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    int channel[2], status;
    pid_t pid;
    char buffer[256];
    const char *message;
    ssize_t n;
    size_t i;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [text]\n", argv[0]);
        return 1;
    }

    message = argc == 2 ? argv[1] : "Hello Solaris! aBcDeF 123";

    if (pipe(channel) == -1) {
        perror("pipe");
        return 1;
    }

    pid = fork();
    if (pid == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return 1;
    }

    if (pid == 0) {
        close(channel[1]);

        for (;;) {
            n = read(channel[0], buffer, sizeof(buffer));
            if (n == 0)
                break;
            if (n == -1) {
                if (errno == EINTR)
                    continue;
                perror("read");
                close(channel[0]);
                _exit(1);
            }

            for (i = 0; i < (size_t)n; i++)
                buffer[i] = (char)toupper((unsigned char)buffer[i]);

            if (write_all(STDOUT_FILENO, buffer, (size_t)n) == -1) {
                perror("write to terminal");
                close(channel[0]);
                _exit(1);
            }
        }

        close(channel[0]);
        _exit(0);
    }

    close(channel[0]);

    if (write_all(channel[1], message, strlen(message)) == -1 ||
        write_all(channel[1], "\n", 1) == -1) {
        perror("write to pipe");
        close(channel[1]);
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR) { }
        return 1;
    }

    close(channel[1]);

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return 1;
        }
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        return 0;

    fprintf(stderr, "Child process failed\n");
    return 1;
}
