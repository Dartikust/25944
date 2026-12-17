#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <signal.h>

/* Ввод и редактирование однобайтового текста. */
static struct termios saved;
static int terminal_mode;

static void restore_terminal(void) {
    if (terminal_mode) tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}

static volatile sig_atomic_t interrupted;
static void stop_input(int sig) { interrupted = sig; }

static int read_line(char *text, size_t capacity) {
    /* Для перенаправленного ввода используем fgets. */
    if (!terminal_mode) return fgets(text, (int)capacity, stdin) != NULL;
    size_t length = 0, cursor = 0;
    text[0] = '\0';
    while (!interrupted) {
        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) != 1) return 0;
        if (ch == '\n' || ch == '\r') {
            text[length++] = '\n';
            text[length] = '\0';
            printf("\n");
            return 1;
        }
        if (ch == 4) return 0; /* Ctrl-D */
        /* Обрабатываем управляющую последовательность. */
        if (ch == 27) {
            unsigned char prefix, key;
            if (read(STDIN_FILENO, &prefix, 1) != 1) return 0;
            if (prefix != '[' && prefix != 'O') continue;
            if (read(STDIN_FILENO, &key, 1) != 1) return 0;
            if (key == 'D' && cursor > 0) --cursor;
            if (key == 'C' && cursor < length) ++cursor;
            if (key == 'H') cursor = 0;
            if (key == 'F') cursor = length;
            if (key >= '0' && key <= '9') {
                unsigned char end;
                do {
                    if (read(STDIN_FILENO, &end, 1) != 1) return 0;
                } while (end < 0x40 || end > 0x7e);
                if (key == '3' && end == '~' && cursor < length) {
                    memmove(text + cursor, text + cursor + 1, length - cursor);
                    --length;
                }
            }
        } else if (ch == 127 || ch == 8) {
            if (cursor > 0) {
                memmove(text + cursor - 1, text + cursor, length - cursor + 1);
                --cursor;
                --length;
            }
        } else if (ch >= 32 && length + 2 < capacity) {
            memmove(text + cursor + 1, text + cursor, length - cursor + 1);
            text[cursor++] = (char)ch;
            ++length;
        }
        printf("\r\033[2K%s", text);
        if (cursor < length) printf("\033[%zuD", length - cursor);
        fflush(stdout);
    }
    return 0;
}

struct node {
    char *text;
    struct node *next;
};

int main(void) {
    char buffer[1024];
    struct node *head = NULL, *tail = NULL;

    if (isatty(STDIN_FILENO)) {
        if (tcgetattr(STDIN_FILENO, &saved) == -1) return 1;
        struct termios mode = saved;
        /* Отключаем эхо и построчный ввод. */
        mode.c_lflag &= (tcflag_t)~(ICANON | ECHO);
        mode.c_cc[VMIN] = 1;
        mode.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) return 1;
        terminal_mode = 1;
        atexit(restore_terminal);
        struct sigaction action;
        memset(&action, 0, sizeof(action));
        action.sa_handler = stop_input;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, NULL);
        sigaction(SIGTERM, &action, NULL);
    }

    /* Добавляем строку в конец списка. */
    while (read_line(buffer, sizeof(buffer)) && buffer[0] != '.') {
        struct node *item = malloc(sizeof(*item));
        if (!item) return 1;
        item->text = malloc(strlen(buffer) + 1);
        if (!item->text) { free(item); return 1; }
        strcpy(item->text, buffer);
        item->next = NULL;

        if (head == NULL) head = item;
        else tail->next = item;
        tail = item;
    }

    restore_terminal();
    terminal_mode = 0;

    /* Выводим список и освобождаем память. */
    while (head != NULL) {
        struct node *next = head->next;
        printf("%s", head->text);
        free(head->text);
        free(head);
        head = next;
    }
    return 0;
}
