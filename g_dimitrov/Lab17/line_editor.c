#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define WIDTH 40
#define CTRL_D 4
#define CTRL_W 23

static void erase(int count)
{
    while (count > 0) {
        fputs("\b \b", stdout);
        count--;
    }
}

int main(void)
{
    struct termios saved, mode;
    char line[WIDTH + 1] = "";
    char *word;
    int length = 0;
    int old_length;
    int key;
    long disabled;
    int result = EXIT_SUCCESS;

    if (tcgetattr(STDIN_FILENO, &saved) == -1) {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    disabled = fpathconf(STDIN_FILENO, _PC_VDISABLE);
    mode = saved;

    //Отключаем эхо и автоматическую обработку клавиш.
    mode.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    mode.c_iflag &= ~(IXON | ICRNL | INLCR | IGNCR | ISTRIP);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }

    setvbuf(stdin, NULL, _IONBF, 0);

    while ((key = getchar()) != EOF) {
        if (key == CTRL_D && length == 0)
            break;

        if (key == saved.c_cc[VERASE] && key != disabled) {
            if (length > 0) {
                erase(1);
                length--;
            }
        } else if (key == saved.c_cc[VKILL] && key != disabled) {
            erase(length);
            length = 0;
        } else if (key == CTRL_W) {
            // Отсчитываем с конца пробелы, а потом последнее слово.
            old_length = length;
            while (length > 0 && line[length - 1] == ' ')
                length--;
            while (length > 0 && line[length - 1] != ' ')
                length--;
            erase(old_length - length);
        } else if (isprint(key)) {
            if (length == WIDTH) {
                // Последнее слово начинается после последнего пробела.
                word = strrchr(line, ' ');
                length = 0;

                if (key != ' ' && word != NULL) {
                    word++;
                    length = strlen(word);
                    erase(length);
                    memmove(line, word, length + 1);
                }

                line[length] = '\0';
                fputs("\n\r", stdout);
                fputs(line, stdout);
            }

            line[length] = key;
            length++;
            putchar(key);
        } else {
            putchar('\a');
        }

        line[length] = '\0';
        if (fflush(stdout) == EOF || ferror(stdout)) {
            perror("stdout");
            result = EXIT_FAILURE;
            break;
        }
    }

    if (ferror(stdin)) {
        perror("getchar");
        result = EXIT_FAILURE;
    }

    // Возвращаем исходные настройки терминала.
    if (tcsetattr(STDIN_FILENO, TCSANOW, &saved) == -1) {
        perror("restore terminal");
        return EXIT_FAILURE;
    }

    return result;
}