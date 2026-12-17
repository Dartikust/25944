#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Используемый файл: %s <файл>\n", argv[0]);
        return 1;
    }

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        execlp("cat", "cat", "--", argv[1], (char *)NULL);
        perror("execlp");
        _exit(1);
    }

    /*
    if (wait(NULL) == -1) {
        perror("wait");
        return 1;
    }
    */

    printf("Дочерний процесс завершён\n");
    return 0;
}