#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define WIDTH 40

static void erase_char(void)
{
    fputs("\b \b", stdout);
}

static void erase_last_word(char line[], int *length)
{
    while (*length > 0 && line[*length - 1] == ' ') {
        (*length)--;
        erase_char();
    }
    while (*length > 0 && line[*length - 1] != ' ') {
        (*length)--;
        erase_char();
    }
}

static void add_character(char line[], int *length, char c)
{
    int i, start, word_start, word_length;

    if (*length < WIDTH) {
        line[*length] = c;
        (*length)++;
        putchar(c);
        return;
    }

    if (c == ' ') {
        putchar('\n');
        *length = 0;
        return;
    }

    start = *length;
    while (start > 0 && line[start - 1] != ' ')
        start--;

    if (start == 0) {
        putchar('\n');
        *length = 0;
    } else {
        word_start = start;
        word_length = *length - word_start;

        for (i = 0; i < word_length; i++)
            erase_char();

        while (start > 0 && line[start - 1] == ' ') {
            erase_char();
            start--;
        }

        putchar('\n');
        memmove(line, line + word_start, (size_t)word_length);
        *length = word_length;

        for (i = 0; i < *length; i++)
            putchar(line[i]);
    }

    line[*length] = c;
    (*length)++;
    putchar(c);
}

int main(void)
{
    struct termios original, settings;
    unsigned char c;
    char line[WIDTH + 1];
    int length = 0;
    ssize_t n;

    if (tcgetattr(STDIN_FILENO, &original) == -1) {
        perror("tcgetattr");
        return 1;
    }

    settings = original;
    settings.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    settings.c_iflag &= ~(IXON | IXOFF);
    settings.c_cc[VMIN] = 1;
    settings.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &settings) == -1) {
        perror("tcsetattr");
        return 1;
    }

    puts("Line editor: Backspace, Ctrl-U, Ctrl-W, Enter.");
    puts("To exit: Ctrl-D at the beginning of a line.");
    fflush(stdout);

    for (;;) {
        n = read(STDIN_FILENO, &c, 1);

        if (n == 0)
            break;

        if (n == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            break;
        }

        if (c == original.c_cc[VERASE] || c == 8 || c == 127) {
            if (length > 0) {
                length--;
                erase_char();
            } else {
                putchar('\a');
            }
        } else if (c == original.c_cc[VKILL]) {
            while (length > 0) {
                length--;
                erase_char();
            }
        } else if (c == 23) {
            erase_last_word(line, &length);
        } else if (c == 4) {
            if (length == 0) {
                putchar('\n');
                fflush(stdout);
                break;
            }
            putchar('\a');
        } else if (c == '\n' || c == '\r') {
            putchar('\n');
            length = 0;
        } else if (isprint(c)) {
            add_character(line, &length, (char)c);
        } else {
            putchar('\a');
        }

        fflush(stdout);
    }

    if (tcsetattr(STDIN_FILENO, TCSANOW, &original) == -1) {
        perror("restore terminal");
        return 1;
    }

    return 0;
}
