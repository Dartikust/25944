#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int write_all(int fd, const unsigned char *buffer, size_t length)
{
    for (size_t offset = 0; offset < length;) {
        ssize_t written = write(fd, buffer + offset, length - offset);
        if (written == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("write");
            return EXIT_FAILURE;
        }
        offset += (size_t)written;
    }

    return EXIT_SUCCESS;
}

static int send_line(int fd)
{
    unsigned char buffer[256];
    size_t length = 0;
    int c;

    while ((c = fgetc(stdin)) != EOF) {
        buffer[length++] = (unsigned char)c;
        if (c == '\n') {
            return write_all(fd, buffer, length);
        }
        if (length == sizeof buffer) {
            if (write_all(fd, buffer, length) != EXIT_SUCCESS) {
                return EXIT_FAILURE;
            }
            length = 0;
        }
    }

    if (ferror(stdin)) {
        perror("fgetc");
        return EXIT_FAILURE;
    }
    return write_all(fd, buffer, length);
}

int main(void)
{
    int channel[2];
    if (pipe(channel) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t child = fork();
    if (child == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return EXIT_FAILURE;
    }

    if (child == 0) {
        close(channel[0]);
        int result = send_line(channel[1]);
        close(channel[1]);
        _exit(result);
    }

    close(channel[1]);
    int result = EXIT_SUCCESS;
    unsigned char buffer[256];
    ssize_t count;
    while ((count = read(channel[0], buffer, sizeof buffer)) != 0) {
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read");
            result = EXIT_FAILURE;
            break;
        }

        for (ssize_t i = 0; i < count; ++i) {
            buffer[i] = (unsigned char)toupper(buffer[i]);
        }
        if (fwrite(buffer, 1, (size_t)count, stdout) != (size_t)count) {
            perror("fwrite");
            result = EXIT_FAILURE;
            break;
        }
    }
    close(channel[0]);

    if (fflush(stdout) == EOF) {
        perror("fflush");
        result = EXIT_FAILURE;
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);

    if (waited == -1) {
        perror("waitpid");
        return EXIT_FAILURE;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }
    return result;
}
