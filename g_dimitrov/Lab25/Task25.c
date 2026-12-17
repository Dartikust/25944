#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
    int channel[2];
    pid_t child;
    pid_t waited;
    int status;
    int result = EXIT_SUCCESS;
    int ch;
    unsigned char buffer[256];
    ssize_t count;
    ssize_t i;

    if (pipe(channel) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    child = fork();
    if (child == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return EXIT_FAILURE;
    }

    if (child == 0) {
        close(channel[0]);
        /* Направляем стандартный вывод потомка в канал. */
        if (dup2(channel[1], STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        if (channel[1] != STDOUT_FILENO)
            close(channel[1]);

        while ((ch = getchar()) != EOF) {
            if (putchar(ch) == EOF) {
                perror("pipe output");
                _exit(EXIT_FAILURE);
            }
            if (ch == '\n')
                break;
        }

        if (ferror(stdin)) {
            perror("stdin");
            _exit(EXIT_FAILURE);
        }
        if (fflush(stdout) == EOF) {
            perror("pipe output");
            _exit(EXIT_FAILURE);
        }

        _exit(EXIT_SUCCESS);
    }

    /* Родитель только читает из канала. */
    close(channel[1]);

    while (1) {
        count = read(channel[0], buffer, sizeof(buffer));

        if (count == 0)
            break;

        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            result = EXIT_FAILURE;
            break;
        }

        for (i = 0; i < count; i++)
            buffer[i] = (unsigned char)toupper(buffer[i]);

        if (fwrite(buffer, 1, (size_t)count, stdout) != (size_t)count) {
            perror("stdout");
            result = EXIT_FAILURE;
            break;
        }
    }

    close(channel[0]);

    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);

    if (waited == -1) {
        perror("waitpid");
        return EXIT_FAILURE;
    }
    if (fflush(stdout) == EOF) {
        perror("stdout");
        return EXIT_FAILURE;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    return result;
}