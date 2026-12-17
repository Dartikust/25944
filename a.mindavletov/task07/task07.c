#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>

volatile sig_atomic_t expired = 0;

void timeout(int sig) {
    (void)sig;
    expired = 1;
}
#include <sys/mman.h>
#include <sys/stat.h>

/* Не более 1000 строк по 1023 байта. */
int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: %s file\n", argv[0]);
        return 1;
    }

    int file = open(argv[1], O_RDONLY);
    if (file == -1) {
        perror(argv[1]);
        return 1;
    }

    off_t offsets[1000];
    int lengths[1000];
    int count = 0;
    int length = 0;
    off_t start = 0;

    struct stat info;
    if (fstat(file, &info) == -1) {
        perror("fstat");
        close(file);
        return 1;
    }

    char *data = NULL;
    if (info.st_size > 0) {
        /* Отображаем файл в память. */
        data = mmap(NULL, (size_t)info.st_size, PROT_READ, MAP_PRIVATE, file, 0);
        if (data == MAP_FAILED) {
            perror("mmap");
            close(file);
            return 1;
        }
    }

    for (off_t i = 0; i < info.st_size; i++) {
        length++;
        if (length > 1023 || count == 1000) goto too_large;
        if (data[i] == '\n') {
            offsets[count] = start;
            lengths[count] = length;
            count++;
            start = i + 1;
            length = 0;
        }
    }

    /* Учитываем строку без финального \n. */
    if (length > 0) {
        offsets[count] = start;
        lengths[count] = length;
        count++;
    }

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = timeout;
    sigemptyset(&action.sa_mask);
    /* SA_RESTART не ставим: scanf должен прерваться по alarm. */
    sigaction(SIGALRM, &action, NULL);

    for (;;) {
        int number;
        printf("Line (1..%d, 0 = exit): ", count);
        fflush(stdout);

        expired = 0;
        alarm(5);
        int answer = scanf("%d", &number);
        alarm(0);

        if (expired) {
            puts("\nTime is up. Entire file:");
            if (info.st_size > 0) {
                fwrite(data, 1, (size_t)info.st_size, stdout);
            }
            break;
        }
        if (answer != 1 || number == 0) break;

        if (number < 1 || number > count) {
            puts("No such line");
            continue;
        }

        int index = number - 1;
        /* Выводим выбранную строку. */
        printf("%.*s", lengths[index], data + offsets[index]);
        if (data[offsets[index] + lengths[index] - 1] != '\n') putchar('\n');
    }

    if (data != NULL) munmap(data, (size_t)info.st_size);
    close(file);
    return 0;

too_large:
    fprintf(stderr, "Maximum: 1000 lines, 1023 bytes per line\n");
    if (data != NULL) munmap(data, (size_t)info.st_size);
    close(file);
    return 1;
}
