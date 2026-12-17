#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static int transfer(int from, int to, int uppercase)
{
    unsigned char buffer[4096];
    for (;;) {
        ssize_t count = read(from, buffer, sizeof buffer);
        if (count == 0)
            return 0;
        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            return 1;
        }

        if (uppercase) {
            for (ssize_t i = 0; i < count; ++i)
                buffer[i] = (unsigned char)toupper(buffer[i]);
        }

        ssize_t sent = 0;
        while (sent < count) {
            ssize_t written = write(to, buffer + sent, (size_t)(count - sent));
            if (written == -1) {
                if (errno == EINTR)
                    continue;
                perror("write");
                return 1;
            }
            sent += written;
        }
    }
}

int main(void)
{
    struct sigaction action = {0};
    action.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGPIPE, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    int channel[2];
    if (pipe(channel) == -1) {
        perror("pipe");
        return 1;
    }

    pid_t child = fork();
    if (child == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return 1;
    }

    if (child == 0) {
        close(channel[1]);
        int status = transfer(channel[0], STDOUT_FILENO, 1);
        close(channel[0]);
        _exit(status);
    }

    close(channel[0]);
    int status = transfer(STDIN_FILENO, channel[1], 0);
    close(channel[1]);

    int child_status;
    pid_t result;
    do {
        result = waitpid(child, &child_status, 0);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        perror("waitpid");
        return 1;
    }
    return status != 0 || !WIFEXITED(child_status) || WEXITSTATUS(child_status) != 0;
}
