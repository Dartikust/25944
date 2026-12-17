#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>

typedef struct {
    long offset;
    int length;
} LineInfo;

static char *g_data = NULL;
static size_t g_size = 0;
static int g_first_input_done = 0; 

static void alarm_handler(int sig)
{
    (void)sig;
    static const char msg[] = "\n5 секунд прошлр, выводится весь файл:\n";
    write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    if (g_data && g_size > 0)
        write(STDOUT_FILENO, g_data, g_size);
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
    
    struct stat st;
    if (fstat(fd, &st) == -1) { perror("fstat"); close(fd); return 1; }
    
    g_size = (size_t)st.st_size;
    if (g_size == 0) {
        fprintf(stderr, "Empty file\n");
        close(fd);
        return 1;
    }
    
    g_data = mmap(NULL, g_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (g_data == MAP_FAILED) { perror("mmap"); close(fd); return 1; }
    
    LineInfo *table = NULL;
    int num_lines = 0, capacity = 0;
    long line_start = 0;
    
    for (size_t i = 0; i < g_size; i++) {
        if (g_data[i] == '\n') {
            if (num_lines >= capacity) {
                capacity = capacity ? capacity * 2 : 16;
                LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
                if (!tmp) { perror("realloc"); munmap(g_data, g_size); close(fd); free(table); return 1; }
                table = tmp;
            }
            table[num_lines].offset = line_start;
            table[num_lines].length = (int)(i - line_start);
            num_lines++;
            line_start = (long)i + 1;
        }
    }
    if ((size_t)line_start < g_size) {
        if (num_lines >= capacity) {
            capacity = capacity ? capacity * 2 : 16;
            LineInfo *tmp = realloc(table, capacity * sizeof(LineInfo));
            if (!tmp) { perror("realloc"); munmap(g_data, g_size); close(fd); free(table); return 1; }
            table = tmp;
        }
        table[num_lines].offset = line_start;
        table[num_lines].length = (int)(g_size - line_start);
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
    while (1) {
        printf("line num (0 to quit, 5 sec timeout on first try):");
        fflush(stdout);

        if (!g_first_input_done) {
            alarm(5);
        } else {
            alarm(0); 
        }
        
        if (!fgets(input, sizeof(input), stdin)) {
            alarm(0);
            break;
        }
        
        alarm(0);
        g_first_input_done = 1;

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
        printf("%.*s\n", table[idx].length, g_data + table[idx].offset);
    }
    
    munmap(g_data, g_size);
    close(fd);
    free(table);
    return 0;
}