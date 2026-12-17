#include <unistd.h>
#include <stdio.h>
#include <sys/wait.h>

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Укажите команду\n");
        return 1;
    }

    int status;
    pid_t pid;

    switch (pid = fork()) {
        case -1:
            perror("fork");
            return 1;

        case 0:
            execvp(argv[1], &argv[1]);
            perror("execvp");
            _exit(1);

        default:
            if (waitpid(pid, &status, 0) == -1) {
                perror("waitpid");
                return 1;
            }

            printf("%d\n", status);
    }

    return 0;
}