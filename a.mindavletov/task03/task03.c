#include <stdio.h>
#include <unistd.h>

void check_file(char *name) {
    printf("UID = %lu, EUID = %lu\n",
           (unsigned long)getuid(), (unsigned long)geteuid());

    FILE *file = fopen(name, "r+");
    if (file == NULL) {
        perror(name);
    } else {
        puts("File opened");
        fclose(file);
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: %s file\n", argv[0]);
        return 1;
    }

    check_file(argv[1]);

    /* Приравниваем эффективный UID к реальному. */
    if (setuid(getuid()) == -1) {
        perror("setuid");
        return 1;
    }

    check_file(argv[1]);
    return 0;
}
