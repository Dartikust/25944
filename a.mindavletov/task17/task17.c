#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <signal.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

static struct termios saved;
static volatile sig_atomic_t stopped;
static void restore(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}
static void stop(int sig) {
    stopped = sig;
}
static void erase(void) {
    printf("\b \b");
}

int main(void) {
    if (tcgetattr(STDIN_FILENO, &saved) == -1) { perror("terminal"); return 1; }
    struct termios mode = saved;
    /* Читаем клавиши по одной, без эха. */
    mode.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) { perror("tcsetattr"); return 1; }
    /* При выходе восстанавливаем терминал. */
    atexit(restore);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = stop;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    char line[41];
    int length = 0, escape = 0;
    unsigned char ch;
    while (!stopped) {
        ssize_t n = read(STDIN_FILENO, &ch, 1);
        if (n <= 0) { if (n < 0 && errno == EINTR && !stopped) continue; break; }
        /* Пропускаем последовательности стрелок. */
        if (escape == 1) {
            escape = (ch == '[' || ch == 'O') ? 2 : 0;
            continue;
        }
        if (escape == 2) {
            if (ch >= 0x40 && ch <= 0x7e) escape = 0;
            continue;
        }
        if (ch == 27) { escape = 1; continue; }
        if (ch == saved.c_cc[VEOF]) {
            if (length == 0) break;
            putchar('\a');
        } else if (ch == saved.c_cc[VERASE] || ch == 127 || ch == 8) {
            if (length > 0) { --length; erase(); }
        } else if (ch == saved.c_cc[VKILL]) { /* Обычно Ctrl-U */
            while (length > 0) { --length; erase(); }
        } else if (ch == 23) { /* Ctrl-W */
            while (length > 0 && line[length - 1] == ' ') { --length; erase(); }
            while (length > 0 && line[length - 1] != ' ') { --length; erase(); }
        } else if (ch == '\n' || ch == '\r') {
            putchar('\n');
            length = 0;
        } else if (isprint(ch)) {
            /* Перенос слова после 40-го столбца. */
            if (length == 40) {
                int start = length;
                if (ch != ' ') {
                    while (start > 0 && line[start - 1] != ' ') --start;
                }
                /* Длинное слово разбиваем. */
                if (start == 0 || ch == ' ') {
                    putchar('\n');
                    length = 0;
                } else {
                    int word_length = length - start;
                    for (int i = 0; i < word_length; ++i) erase();
                    putchar('\n');
                    memmove(line, line + start, (size_t)word_length);
                    length = word_length;
                    fwrite(line, 1, (size_t)length, stdout);
                }
            }
            line[length++] = (char)ch;
            putchar(ch);
        } else {
            putchar('\a');
        }
        fflush(stdout);
    }
    return 0;
}
