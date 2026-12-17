#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#define MAX_LINES 10000
#define MAX_LINE_LEN 256

typedef struct {
    long offset;
    int length;
} LineInfo;

static void usage(const char *prog)
{
    printf("число  — вывести строку\n");
    printf("0 — выход\n");
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { perror("open"); return 1; }

    LineInfo *table = NULL;
    int num_lines = 0, capacity = 0;
    long line_start = 0;
    char ch;
    int overflow = 0;

    while (read(fd, &ch, 1) == 1) {
        long current_pos = lseek(fd, 0L, SEEK_CUR);
        if (current_pos < 0) { perror("lseek"); break; }

        if (ch == '\n') {
            int line_len = (int)(current_pos - line_start - 1);

            if (line_len > MAX_LINE_LEN) {
                fprintf(stderr, "Строка %d слишком длинная, пропущена\n",
                        num_lines + 1);
                line_start = current_pos;
                continue;
            }

            if (num_lines >= MAX_LINES) {
                fprintf(stderr, "Превышен лимит строк (%d)\n", MAX_LINES);
                overflow = 1;
                break;
            }

            if (num_lines >= capacity) {
                capacity = capacity ? capacity * 2 : 16;
                LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
                if (!tmp) { perror("realloc"); close(fd); free(table); return 1; }
                table = tmp;
            }

            table[num_lines].offset = line_start;
            table[num_lines].length = line_len;
            num_lines++;
            line_start = current_pos;
        }
    }

    long file_end = lseek(fd, 0L, SEEK_CUR);
    if (!overflow && line_start < file_end) {
        int line_len = (int)(file_end - line_start);
        if (line_len <= MAX_LINE_LEN && num_lines < MAX_LINES) {
            if (num_lines >= capacity) {
                capacity = capacity ? capacity * 2 : 16;
                LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
                if (!tmp) { perror("realloc"); close(fd); free(table); return 1; }
                table = tmp;
            }
            table[num_lines].offset = line_start;
            table[num_lines].length = line_len;
            num_lines++;
        }
    }

    printf("--- Debug: Line Table ---\n");
    for (int i = 0; i < num_lines; i++)
        printf("Line %d: Offset = %ld, Length = %d\n",
               i + 1, table[i].offset, table[i].length);
    printf("-------------------------\n");
    printf("Введите номер строки (1..%d), 0 — выход\n", num_lines);

    char input[64];
    while (1) {
        printf("> ");
        fflush(stdout);

        if (!fgets(input, sizeof(input), stdin))
            break;

        char *end = NULL;
        errno = 0;
        long n = strtol(input, &end, 10);

        if (errno || end == input || (*end != '\n' && *end != '\0')) {
            printf("Wrong input\n");
            continue;
        }

        if (n == 0) break;

        if (n < 1 || n > num_lines) {
            printf("Wrong input\n");
            continue;
        }

        int idx = (int)n - 1;
        if (lseek(fd, table[idx].offset, SEEK_SET) == (off_t)-1) {
            perror("lseek");
            continue;
        }

        char *buf = malloc(table[idx].length + 1);
        if (!buf) { perror("malloc"); break; }

        ssize_t got = read(fd, buf, table[idx].length);
        if (got < 0) { perror("read"); free(buf); continue; }
        buf[got] = '\0';

        printf("%s\n", buf);
        free(buf);
    }

    close(fd);
    free(table);
    return 0;
}