#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ulimit.h>
#include <sys/resource.h>
#include <errno.h>

extern char **environ;

struct option {
    int key;
    char *argument;
};

/* Проверяем, что аргумент целиком является числом. */
int read_number(char *text, long *value) {
    char *end;
    errno = 0;
    *value = strtol(text, &end, 10);
    return text[0] != '\0' && *end == '\0' && errno == 0 && *value >= 0;
}

int main(int argc, char **argv) {
    if (argc == 1) {
        printf("Использование: %s [опции]\n", argv[0]);
        puts("-i  Печатает реальные и эффективные идентификаторы пользователя и группы.");
        puts("-s  Процесс становится лидером группы.");
        puts("-p  Печатает идентификаторы процесса, процесса-родителя и группы процессов.");
        puts("-u  Печатает значение ulimit");
        puts("-Unew_ulimit  Изменяет значение ulimit.");
        puts("-c  Печатает размер в байтах core-файла, который может быть создан.");
        puts("-Csize  Изменяет размер core-файла");
        puts("-d  Печатает текущую рабочую директорию");
        puts("-v  Распечатывает переменные среды и их значения");
        puts("-Vname=value  Вносит новую переменную в среду или изменяет значение существующей переменной.");
        return 0;
    }

    /* Учитываем объединённые ключи, например -ipd. */
    size_t capacity = 1;
    for (int i = 1; i < argc; i++) {
        capacity += strlen(argv[i]);
    }
    struct option *options = malloc(capacity * sizeof(*options));
    if (options == NULL) {
        perror("malloc");
        return 1;
    }

    int count = 0;
    int key;
    while ((key = getopt(argc, argv, "ispuU:cC:dvV:")) != -1) {
        if (key == '?') {
            free(options);
            return 1;
        }
        options[count].key = key;
        options[count].argument = optarg;
        count++;
    }

    int result = 0;
    /* Выполняем ключи справа налево. */
    for (int i = count - 1; i >= 0; i--) {
        char *argument = options[i].argument;
        long value;
        struct rlimit limit;

        if (options[i].key == 'U' || options[i].key == 'C') {
            if (!read_number(argument, &value)) {
                fprintf(stderr, "Invalid number: %s\n", argument);
                result = 1;
                continue;
            }
        }

        switch (options[i].key) {
        case 'i':
            printf("UID=%lu EUID=%lu GID=%lu EGID=%lu\n",
                   (unsigned long)getuid(), (unsigned long)geteuid(),
                   (unsigned long)getgid(), (unsigned long)getegid());
            break;
        case 's':
            if (setpgid(0, 0) == -1) {
                perror("setpgid");
                result = 1;
            }
            break;
        case 'p':
            printf("PID=%ld PPID=%ld PGID=%ld\n",
                   (long)getpid(), (long)getppid(), (long)getpgrp());
            break;
        case 'u':
            printf("ulimit=%ld (512-byte blocks)\n", ulimit(UL_GETFSIZE));
            break;
        case 'U':
            if (ulimit(UL_SETFSIZE, value) == -1) {
                perror("ulimit");
                result = 1;
            }
            break;
        case 'c':
            if (getrlimit(RLIMIT_CORE, &limit) == -1) {
                perror("getrlimit");
                result = 1;
            } else if (limit.rlim_cur == RLIM_INFINITY) {
                puts("core=unlimited");
            } else {
                printf("core=%llu bytes\n", (unsigned long long)limit.rlim_cur);
            }
            break;
        case 'C':
            if (getrlimit(RLIMIT_CORE, &limit) == -1) {
                perror("getrlimit");
                result = 1;
                break;
            }
            /* Максимальный предел не меняем. */
            limit.rlim_cur = (rlim_t)value;
            if (setrlimit(RLIMIT_CORE, &limit) == -1) {
                perror("setrlimit");
                result = 1;
            }
            break;
        case 'd': {
            char directory[4096];
            if (getcwd(directory, sizeof(directory)) == NULL) {
                perror("getcwd");
                result = 1;
            } else {
                puts(directory);
            }
            break;
        }
        case 'v':
            for (int j = 0; environ[j] != NULL; j++) {
                puts(environ[j]);
            }
            break;
        case 'V': {
            char *equal = strchr(argument, '=');
            if (equal == NULL || equal == argument) {
                fprintf(stderr, "Expected name=value\n");
                result = 1;
                break;
            }
            /* Разделяем имя и значение. */
            *equal = '\0';
            if (setenv(argument, equal + 1, 1) == -1) {
                perror("setenv");
                result = 1;
            }
            *equal = '=';
            break;
        }
        }
    }

    free(options);
    return result;
}
