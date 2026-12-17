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

    char symbol;
    ssize_t bytes;
    /* Составляем таблицу строк. */
    while ((bytes = read(file, &symbol, 1)) == 1) {
        length++;
        if (length > 1023 || count == 1000) goto too_large;
        if (symbol == '\n') {
            offsets[count] = start;
            lengths[count] = length;
            count++;
            start = lseek(file, 0, SEEK_CUR);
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
            lseek(file, 0, SEEK_SET);
            char buffer[1024];
            while ((bytes = read(file, buffer, sizeof(buffer))) > 0) {
                fwrite(buffer, 1, (size_t)bytes, stdout);
            }
            break;
        }
        if (answer != 1 || number == 0) break;

        if (number < 1 || number > count) {
            puts("No such line");
            continue;
        }

        int index = number - 1;
        char buffer[1024];
        lseek(file, offsets[index], SEEK_SET);
        bytes = read(file, buffer, (size_t)lengths[index]);
        if (bytes <= 0) break;
        buffer[bytes] = '\0';
        printf("%s", buffer);
        if (buffer[bytes - 1] != '\n') putchar('\n');
    }

    close(file);
    return 0;

too_large:
    fprintf(stderr, "Maximum: 1000 lines, 1023 bytes per line\n");
    close(file);
    return 1;
}
