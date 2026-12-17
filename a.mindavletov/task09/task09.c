#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: %s file [--no-wait]\n", argv[0]);
        return 1;
    }

    pid_t child = fork();
    if (child == -1) {
        perror("fork");
        return 1;
    }

    /* Дочерний процесс запускает cat. */
    if (child == 0) {
        execlp("cat", "cat", argv[1], (char *)NULL);
        perror("cat");
        _exit(1);
    }

    printf("Parent: child PID = %ld\n", (long)child);
    fflush(stdout);

    /* Без --no-wait ждём завершения ребёнка. */
    if (argc < 3 || strcmp(argv[2], "--no-wait") != 0) {
        waitpid(child, NULL, 0);
    }

    puts("Parent: last line");
    return 0;
}
