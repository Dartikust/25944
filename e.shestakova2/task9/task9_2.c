#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[])
{
    pid_t pid;
    int status;

    if (argc != 2) {
        printf("Usage: %s filename\n", argv[0]);
        return 1;
    }

    pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        execlp("cat", "cat", argv[1], (char *)NULL);
        perror("execlp");
        _exit(127);
    }

    printf("Parent process started. PID: %ld\n", (long)getpid());
    printf("Parent is waiting for child process...\n");
    fflush(stdout);

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return 1;
        }
    }

    printf("Child process has finished.\n");
    printf("Parent process finished after child.\n");

    if (WIFEXITED(status))
        return WEXITSTATUS(status);

    return 1;
}
