#include <stdio.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <errno.h>

#define MAX_LEN 40
#define CTRL_D 4
#define CTRL_W 23

void erase_char(void)
{
    write(STDOUT_FILENO, "\b \b", 3);
}

int main(void)
{
    struct termios old_t, new_t;

    if (tcgetattr(STDIN_FILENO, &old_t) == -1) {
        perror("tcgetattr");
        return 1;
    }

    new_t = old_t;
    new_t.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    new_t.c_iflag &= ~(IXON | IXOFF);
    new_t.c_cc[VMIN] = 1;
    new_t.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &new_t) == -1) {
        perror("tcsetattr");
        return 1;
    }

    char line[MAX_LEN];
    unsigned char c;
    int len = 0;
    int result = 0;

    while (1) {
        ssize_t n = read(STDIN_FILENO, &c, 1);

        if (n == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("read");
            result = 1;
            break;
        }

        if (n == 0) {
            break;
        }

        if (c == CTRL_D && len == 0) {
            break;
        } else if (c == old_t.c_cc[VERASE]) {
            if (len > 0) {
                erase_char();
                len--;
            }
        } else if (c == old_t.c_cc[VKILL]) {
            while (len > 0) {
                erase_char();
                len--;
            }
        } else if (c == CTRL_W) {
            while (len > 0 && line[len - 1] == ' ') {
                erase_char();
                len--;
            }

            while (len > 0 && line[len - 1] != ' ') {
                erase_char();
                len--;
            }
        } else if (c == '\n') {
            write(STDOUT_FILENO, "\n", 1);
            len = 0;
        } else if (isprint(c)) {
            if (len == MAX_LEN) {
                if (c == ' ') {
                    write(STDOUT_FILENO, "\n", 1);
                    len = 0;
                    continue;
                }

                int i = len - 1;

                while (i >= 0 && line[i] != ' ') {
                    i--;
                }

                if (i >= 0) {
                    int word_len = len - i - 1;

                    for (int j = 0; j < word_len; j++) {
                        erase_char();
                    }

                    write(STDOUT_FILENO, "\n", 1);

                    for (int j = 0; j < word_len; j++) {
                        line[j] = line[i + 1 + j];
                    }

                    len = word_len;
                    write(STDOUT_FILENO, line, len);
                } else {
                    write(STDOUT_FILENO, "\n", 1);
                    len = 0;
                }
            }

            line[len] = c;
            len++;
            write(STDOUT_FILENO, &c, 1);
        } else {
            write(STDOUT_FILENO, "\a", 1);
        }
    }

    if (tcsetattr(STDIN_FILENO, TCSANOW, &old_t) == -1) {
        perror("tcsetattr");
        return 1;
    }

    return result;
}