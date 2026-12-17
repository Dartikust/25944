#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

enum { LINE_WIDTH = 40, CTRL_D = 4, CTRL_W = 23 };

static struct termios saved_terminal;

static void restore_on_signal(int signal_number)
{
    tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
    _exit(128 + signal_number);
}

static void erase_characters(size_t count)
{
    while (count > 0) {
        fputs("\b \b", stdout);
        --count;
    }
}

static size_t word_start(const char *line, size_t end)
{
    while (end > 0 && line[end - 1] != ' ')
        --end;
    return end;
}

static size_t wrap_line(char *line, unsigned char next)
{
    size_t start = LINE_WIDTH;
    if (next != ' ')
        start = word_start(line, LINE_WIDTH);

    /* A word wider than the line must continue in the next row. */
    if (start == 0)
        start = LINE_WIDTH;

    size_t carried = LINE_WIDTH - start;
    erase_characters(carried);
    fputs("\r\n", stdout);
    memmove(line, line + start, carried);
    fwrite(line, 1, carried, stdout);
    return carried;
}

static int edit_line(void)
{
    char line[LINE_WIDTH];
    size_t length = 0;
    long disabled = fpathconf(STDIN_FILENO, _PC_VDISABLE);
    cc_t erase = saved_terminal.c_cc[VERASE];
    cc_t kill = saved_terminal.c_cc[VKILL];

    for (;;) {
        unsigned char input;
        ssize_t count = read(STDIN_FILENO, &input, 1);
        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            return 1;
        }
        if (count == 0 || (input == CTRL_D && length == 0))
            return 0;

        if (input == erase && erase != disabled) {
            if (length > 0) {
                erase_characters(1);
                --length;
            }
        } else if (input == kill && kill != disabled) {
            erase_characters(length);
            length = 0;
        } else if (input == CTRL_W) {
            size_t end = length;
            while (end > 0 && line[end - 1] == ' ')
                --end;
            size_t start = word_start(line, end);
            erase_characters(length - start);
            length = start;
        } else if (isprint(input)) {
            if (length == LINE_WIDTH)
                length = wrap_line(line, input);
            line[length++] = (char)input;
            putchar(input);
        } else {
            putchar('\a');
        }

        if (fflush(stdout) == EOF || ferror(stdout)) {
            perror("stdout");
            return 1;
        }
    }
}

int main(void)
{
    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1) {
        perror("tcgetattr");
        return 1;
    }

    const int signals[] = { SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGPIPE };
    struct sigaction action = {0};
    action.sa_handler = restore_on_signal;
    sigfillset(&action.sa_mask);
    for (size_t i = 0; i < sizeof signals / sizeof signals[0]; ++i) {
        if (sigaction(signals[i], &action, NULL) == -1) {
            perror("sigaction");
            return 1;
        }
    }

    struct termios terminal = saved_terminal;
    terminal.c_lflag &= ~(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
    terminal.c_iflag &= ~(IXON | IXOFF);
    terminal.c_oflag &= ~OPOST;
    terminal.c_cc[VMIN] = 1;
    terminal.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &terminal) == -1) {
        perror("tcsetattr");
        return 1;
    }

    int status = edit_line();
    if (tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal) == -1) {
        perror("tcsetattr (restore)");
        return 1;
    }
    return status;
}
