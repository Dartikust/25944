#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>

typedef struct {
    long offset;
    int length;
} LineInfo;

static int g_fd = -1;

static void alarm_handler(int sig)
{
    (void)sig;
    static const char msg[] = "\n5 секунд прошло, весь файл:\n";
    write(STDOUT_FILENO, msg, sizeof(msg) - 1);

    lseek(g_fd, 0L, SEEK_SET);
    char buf[4096];
    ssize_t n;
    while ((n = read(g_fd, buf, sizeof(buf))) > 0)
        write(STDOUT_FILENO, buf, n);

    _exit(0);
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file>\n", argv[0]);
        return 1;
    }

    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) { perror("open"); return 1; }
    g_fd = fd;

    LineInfo *table = NULL;
    int num_lines = 0, capacity = 0;
    long line_start = 0;
    long pos = 0;
    char ch;

    while (read(fd, &ch, 1) == 1) {
        pos++;
        if (ch == '\n') {
            if (num_lines >= capacity) {
                capacity = capacity ? capacity * 2 : 16;
                LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
                if (!tmp) { perror("realloc"); close(fd); free(table); return 1; }
                table = tmp;
            }
            table[num_lines].offset = line_start;
            table[num_lines].length = (int)(pos - line_start - 1);
            num_lines++;
            line_start = pos;
        }
    }

    if (line_start < pos) {
        if (num_lines >= capacity) {
            capacity = capacity ? capacity * 2 : 16;
            LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
            if (!tmp) { perror("realloc"); close(fd); free(table); return 1; }
            table = tmp;
        }
        table[num_lines].offset = line_start;
        table[num_lines].length = (int)(pos - line_start);
        num_lines++;
    }

    printf("--- Debug: Line Table ---\n");
    for (int i = 0; i < num_lines; i++)
        printf("Line %d: Offset = %ld, Length = %d\n",
               i + 1, table[i].offset, table[i].length);
    printf("-------------------------\n");

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = alarm_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGALRM, &sa, NULL);

    char input[64];
    int first = 1;

    while (1) {
        if (first)
            printf("line num (0 to quit, 5 sec timeout):");
        else
            printf("line num (0 to quit):");
        fflush(stdout);

        if (first) {
            alarm(5);
        }

        if (!fgets(input, sizeof(input), stdin)) {
            alarm(0);
            break;
        }

        if (first) {
            alarm(0);
            first = 0;
        }

        char *end = NULL;
        long n = strtol(input, &end, 10);

        if (end == input || (*end != '\n' && *end != '\0')) {
            printf("Invalid line number\n");
            continue;
        }

        if (n == 0) break;

        if (n < 1 || n > num_lines) {
            printf("Invalid line number\n");
            continue;
        }

        int idx = (int)n - 1;
        lseek(fd, table[idx].offset, SEEK_SET);

        char *buf = malloc(table[idx].length + 1);
        if (!buf) { perror("malloc"); break; }

        ssize_t got = read(fd, buf, table[idx].length);
        if (got < 0) { perror("read"); free(buf); break; }
        buf[got] = '\0';
        printf("%s\n", buf);
        free(buf);
    }

    close(fd);
    free(table);
    return 0;
}