#ifndef __EXTENSIONS__
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200112L

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* Записываем весь блок, даже если write передал только его часть. */
static int write_all(int fd, const unsigned char *buffer, size_t size)
{
    size_t done = 0;
    ssize_t written;

    while (done < size) {
        written = write(fd, buffer + done, size - done);
        if (written == -1 && errno == EINTR)
            continue;
        if (written <= 0) {
            perror("write");
            return -1;
        }
        done += (size_t)written;
    }
    return 0;
}

/* Убираем CSI/SS3-последовательности специальных клавиш. */
static size_t filter_keys(unsigned char *buffer, size_t size, int *state)
{
    size_t i;
    size_t kept = 0;

    for (i = 0; i < size; i++) {
        unsigned char c = buffer[i];
        if (*state == 1) {
            *state = 0;
            if (c == '[' || c == 'O') {
                *state = 2;
                continue;
            }
        } else if (*state == 2) {
            if (c >= 0x20 && c <= 0x7e) {
                if (c >= 0x40)
                    *state = 0;
                continue;
            }
            *state = 0;
        }
        if (c == 27) {
            *state = 1;
            continue;
        }
        buffer[kept++] = c;
    }
    return kept;
}

/* Родитель фильтрует ввод, ребёнок меняет регистр. */
static int copy_text(int input, int output, int uppercase)
{
    unsigned char buffer[4096];
    ssize_t received;
    ssize_t i;
    int escape_state = 0;

    for (;;) {
        received = read(input, buffer, sizeof(buffer));
        if (received == 0)
            return 0;
        if (received == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            return 1;
        }
        if (!uppercase)
            received = (ssize_t)filter_keys(buffer, (size_t)received, &escape_state);
        if (uppercase)
            for (i = 0; i < received; i++)
                buffer[i] = (unsigned char)toupper(buffer[i]);
        if (write_all(output, buffer, (size_t)received) == -1)
            return 1;
    }
}

int main(void)
{
    int channel[2];
    int status;
    int failed;
    pid_t child;
    pid_t waited;

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return 1;
    }
    if (pipe(channel) == -1) {
        perror("pipe");
        return 1;
    }
    /* Сообщения о процессах отделяем от преобразованного текста. */
    fprintf(stderr, "[Parent PID=%ld] Reading input and sending it to the pipe.\n",
            (long)getpid());
    fflush(stderr);
    child = fork();
    if (child == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return 1;
    }
    if (child == 0) {
        /* Ребёнок читает канал и выводит преобразованный текст. */
        close(channel[1]);
        fprintf(stderr, "[Child PID=%ld, parent PID=%ld] Reading the pipe, converting to uppercase.\n",
                (long)getpid(), (long)getppid());
        fflush(stderr);
        failed = copy_text(channel[0], STDOUT_FILENO, 1);
        close(channel[0]);
        _exit(failed);
    }

    /* Родитель читает стандартный ввод и пишет в канал. */
    close(channel[0]);
    failed = copy_text(STDIN_FILENO, channel[1], 0);
    close(channel[1]);

    /* После закрытия канала ребёнок получает EOF и завершается. */
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1) {
        perror("waitpid");
        return 1;
    }
    if (WIFEXITED(status))
        fprintf(stderr, "\n[Parent PID=%ld] Child PID=%ld finished. Exit status: %d\n",
                (long)getpid(), (long)child, WEXITSTATUS(status));
    else if (WIFSIGNALED(status))
        fprintf(stderr, "\n[Parent PID=%ld] Child PID=%ld terminated by signal %d.\n",
                (long)getpid(), (long)child, WTERMSIG(status));
    return failed || !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}
