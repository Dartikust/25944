#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: %s file\n", argv[0]);
        return 1;
    }
    printf("parent started\n");
    printf("parent: printing %s\n", argv[1]);
    fflush(stdout);

    pid_t child = fork();

    if (child == -1)
    {
        perror("fork");
        return 1;
    }

    if (child == 0)
    {
        execlp("cat", "cat", argv[1], (char *)NULL);
        perror("execlp");
        _exit(127);
    }

    int status;

    while (waitpid(child, &status, 0) == -1)
    {
        if (errno == EINTR)
            continue;

        perror("waitpid");
        return 1;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
}
