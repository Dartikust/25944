#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>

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

    for (;;) {
        int number;
        printf("Line (1..%d, 0 = exit): ", count);
        fflush(stdout);
        if (scanf("%d", &number) != 1 || number == 0) break;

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
