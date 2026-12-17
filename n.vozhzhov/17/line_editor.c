#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <errno.h>
#include <sys/types.h>

#define MAX_BUF    4096
#define LINE_WIDTH 40

static struct termios saved_tio;
static int raw_active = 0;
static int rows_used  = 1;
static unsigned char erase_ch = 0x7f;
static unsigned char kill_ch  = 0x15;

static void restore_terminal(void){
    if (raw_active){
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_tio);
        raw_active = 0;
    }
}

static void die(const char *what){
    restore_terminal();
    perror(what);
    exit(EXIT_FAILURE);
}

static void enable_raw_mode(void){
    struct termios t;
    if (tcgetattr(STDIN_FILENO, &saved_tio) == -1)
        die("tcgetattr");
    t = saved_tio;
    t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);
    t.c_iflag &= ~(tcflag_t)(IXON | ICRNL | INLCR | BRKINT);
    t.c_cc[VMIN]  = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &t) == -1)
        die("tcsetattr");
    raw_active = 1;
    atexit(restore_terminal);
    erase_ch = saved_tio.c_cc[VERASE];
    kill_ch  = saved_tio.c_cc[VKILL];
}

static int render(const char *buf, int len){
    int rows = 1, col = 0, i = 0;
    while (i < len){
        if (buf[i] == ' '){
            if (col == LINE_WIDTH){ putchar('\n'); rows++; col = 0; }
            putchar(' ');
            col++;
            i++;
            continue;
        }
        int w = 0;
        while (i + w < len && buf[i + w] != ' ') w++;
        if (col > 0 && col + w > LINE_WIDTH){
            putchar('\n');
            rows++;
            col = 0;
        }
        for (int k = 0; k < w; k++){
            if (col == LINE_WIDTH){ putchar('\n'); rows++; col = 0; }
            putchar(buf[i + k]);
            col++;
        }
        i += w;
    }
    return rows;
}

static void redraw(const char *buf, int len){
    if (rows_used > 1)
        printf("\033[%dA", rows_used - 1);
    printf("\r\033[J> ");
    rows_used = render(buf, len);
    fflush(stdout);
}

int main(void){
    char buf[MAX_BUF];
    int len = 0;
    unsigned char c;
    ssize_t n;
    int skip_esc = 0; 
    enable_raw_mode();
    printf("> ");
    fflush(stdout);
    for (;;){
        n = read(STDIN_FILENO, &c, 1);
        if (n == -1){
            if (errno == EINTR) continue;
            die("read");
        }
        if (n == 0) continue;
        if (skip_esc > 0) {
            skip_esc--;
            continue;
        }
        if (c == 27) {
            write(STDOUT_FILENO, "\a", 1);
            skip_esc = 2;
            continue;
        }
        if (c == 4){
            if (len == 0){
                printf("\r\nExiting...\n");
                fflush(stdout);
                break;
            }
            write(STDOUT_FILENO, "\a", 1);
            continue;
        }
        if (c == erase_ch || c == 8 || c == 0x7f){
            if (len > 0) len--;
            else { write(STDOUT_FILENO, "\a", 1); continue; }
            redraw(buf, len);
            continue;
        }
        if (c == kill_ch || c == 21){
            int last_line_len = 0;
            int col = 0;
            int i = 0;
            while (i < len) {
                if (buf[i] == ' ') {
                    if (col == LINE_WIDTH) { col = 0; last_line_len = 0; }
                    col++;
                    last_line_len++;
                    i++;
                    continue;
                }
                int w = 0;
                while (i + w < len && buf[i + w] != ' ') w++;
                if (col > 0 && col + w > LINE_WIDTH) {
                    col = 0;
                    last_line_len = 0;
                }
                for (int k = 0; k < w; k++) {
                    if (col == LINE_WIDTH) { col = 0; last_line_len = 0; }
                    col++;
                    last_line_len++;
                }
                i += w;
            }
            len -= last_line_len;
            if (len < 0) len = 0;
            redraw(buf, len);
            continue;
        }
        if (c == 23){
            int i = len;
            while (i > 0 && isspace((unsigned char)buf[i - 1])) i--;
            while (i > 0 && !isspace((unsigned char)buf[i - 1])) i--;
            len = i;
            redraw(buf, len);
            continue;
        }
        if (c == '\r' || c == '\n'){
            putchar('\n');
            fflush(stdout);
            len = 0;
            rows_used = 1;
            printf("> ");
            fflush(stdout);
            continue;
        }
        if (isprint(c)){
            if (len < MAX_BUF - 1){
                buf[len++] = (char)c;
                redraw(buf, len);
            } else {
                write(STDOUT_FILENO, "\a", 1);
            }
            continue;
        }
        write(STDOUT_FILENO, "\a", 1);
    }
    return 0;
}