#ifndef __EXTENSIONS__
#define __EXTENSIONS__ 1
#endif
#define _XOPEN_SOURCE 600

#include <errno.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

#define LINE_WIDTH 40

static struct termios saved_terminal;
static volatile sig_atomic_t terminal_changed;
static wchar_t line[LINE_WIDTH];
static int length;
static int columns;

/* Возвращаем исходные настройки терминала. */
static void restore_terminal(void)
{
    if (terminal_changed) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_terminal);
        terminal_changed = 0;
    }
}

static void on_signal(int signal_number)
{
    restore_terminal();
    _exit(128 + signal_number);
}

/* Стираем последний символ с учётом его ширины. */
static void erase_last(void)
{
    int width = wcwidth(line[--length]);

    columns -= width;
    while (width-- > 0)
        fputs("\b \b", stdout);
}

static void new_line(void)
{
    putchar('\n');
    length = 0;
    columns = 0;
}

static void display_character(wchar_t c)
{
    line[length++] = c;
    columns += wcwidth(c);
    printf("%lc", (wint_t)c);
}

/* Переносим слово, которое пересекает границу строки. */
static void add_character(wchar_t c)
{
    wchar_t word[LINE_WIDTH];
    int start;
    int word_length;
    int word_columns;
    int i;

    if (columns + wcwidth(c) > LINE_WIDTH) {
        if (c == L' ') {
            new_line();
        } else {
            start = length;
            while (start > 0 && line[start - 1] != L' ')
                start--;

            if (start == 0) {
                /* Слово длиннее строки продолжаем на следующей. */
                new_line();
                display_character(c);
                return;
            }

            word_columns = wcwidth(c);
            for (i = start; i < length; i++)
                word_columns += wcwidth(line[i]);

            if (word_columns > LINE_WIDTH) {
                /* Слово длиннее строки продолжаем на следующей. */
                new_line();
                display_character(c);
                return;
            }

            word_length = length - start;
            memcpy(word, line + start,
                   (size_t)word_length * sizeof(*word));

            while (length > start)
                erase_last();

            new_line();

            for (i = 0; i < word_length; i++)
                display_character(word[i]);
        }
    }

    display_character(c);
}

int main(void)
{
    struct termios termios_terminal;
    struct sigaction action;
    int signals[] = {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE};
    size_t i;
    mbstate_t state;
    wchar_t c;
    unsigned char byte;
    ssize_t received;
    size_t converted;
    int failed = 0;
    int escape_state = 0;

    /* При недоступной локали используем стандартную C. */
    if (setlocale(LC_CTYPE, "") == NULL)
        setlocale(LC_CTYPE, "C");

    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1) {
        perror("tcgetattr");
        return 1;
    }

    if (atexit(restore_terminal) != 0)
        return 1;

    /* Восстанавливаем терминал при завершающих сигналах. */
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);

    for (i = 0; i < sizeof(signals) / sizeof(signals[0]); i++) {
        if (sigaction(signals[i], &action, NULL) == -1) {
            perror("sigaction");
            return 1;
        }
    }

    /* Отключаем эхо и ожидание Enter. */
    termios_terminal = saved_terminal;
    termios_terminal.c_lflag &=
        ~(ICANON | ECHO | ECHONL | IEXTEN | ISIG);
    termios_terminal.c_iflag &=
        ~(IXON | IXOFF | ICRNL | INLCR | IGNCR | ISTRIP);

    termios_terminal.c_cc[VMIN] = 1;
    termios_terminal.c_cc[VTIME] = 0;

    setvbuf(stdout, NULL, _IONBF, 0);

    terminal_changed = 1;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &termios_terminal) == -1) {
        perror("tcsetattr");
        return 1;
    }

    memset(&state, 0, sizeof(state));

    while (!ferror(stdout)) {
        received = read(STDIN_FILENO, &byte, 1);

        if (received == 0)
            break;

        if (received == -1) {
            if (errno == EINTR)
                continue;

            perror("read");
            failed = 1;
            break;
        }

        /* Пропускаем CSI/SS3: стрелки, Shift+стрелки, Home, Delete, F-клавиши. */
        if (escape_state == 1) {
            escape_state = 0;
            if (byte == '[' || byte == 'O') {
                escape_state = 2;
                continue;
            }
        } else if (escape_state == 2) {
            if (byte >= 0x20 && byte <= 0x7e) {
                if (byte >= 0x40)
                    escape_state = 0;
                continue;
            }
            escape_state = 0;
        }

        if (byte == 27) {
            memset(&state, 0, sizeof(state));
            escape_state = 1;
            putchar('\a');
            continue;
        }

        /* ERASE и KILL берём из настроек терминала. */
        if (byte == saved_terminal.c_cc[VERASE] ||
            byte == saved_terminal.c_cc[VKILL] ||
            byte == 23 || byte == 4 ||
            byte == '\r' || byte == '\n') {

            memset(&state, 0, sizeof(state));

            if (byte == 4) {
                /* Ctrl+D завершает ввод только в начале строки. */
                if (length == 0)
                    break;

                putchar('\a');
            } else if (byte == '\r' || byte == '\n') {
                new_line();
            } else if (byte == saved_terminal.c_cc[VERASE]) {
                if (length > 0)
                    erase_last();
            } else if (byte == saved_terminal.c_cc[VKILL]) {
                while (length > 0)
                    erase_last();
            } else {
                /* Ctrl+W удаляет последнее слово и пробелы после него. */
                while (length > 0 && line[length - 1] == L' ')
                    erase_last();

                while (length > 0 && line[length - 1] != L' ')
                    erase_last();
            }

            continue;
        }

        /* Собираем символ из поступающих байтов. */
        converted = mbrtowc(&c, (const char *)&byte, 1, &state);

        if (converted == (size_t)-2)
            continue;

        if (converted == (size_t)-1 ||
            !iswprint(c) || wcwidth(c) <= 0) {
            memset(&state, 0, sizeof(state));
            putchar('\a');
            continue;
        }

        add_character(c);
    }

    if (ferror(stdout)) {
        fputs("Cannot write to terminal.\n", stderr);
        failed = 1;
    }

    restore_terminal();
    return failed;
}
