#ifndef TERMINAL_INPUT_H
#define TERMINAL_INPUT_H

#include "socket_io.h"

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <termios.h>

#define LINE_LIMIT 80

enum EscapeState {
    NORMAL_INPUT,
    AFTER_ESCAPE,
    ESCAPE_SEQUENCE,
    CONTROL_STRING,
    STRING_ESCAPE
};

static volatile sig_atomic_t inputSignal = 0;

static void handleInputSignal(int number)
{
    inputSignal = number;
}

static int filterEscape(enum EscapeState *state, unsigned char key)
{
    if (*state != NORMAL_INPUT &&
        (key == '\n' || key == '\r' || key == 4 ||
         key == 21 || key == 8 || key == 127)) {
        *state = NORMAL_INPUT;
        return 0;
    }

    switch (*state) {
    case NORMAL_INPUT:
        if (key != 27)
            return 0;

        *state = AFTER_ESCAPE;
        return 1;

    case AFTER_ESCAPE:
        if (key == '[' || key == 'O') {
            *state = ESCAPE_SEQUENCE;
        } else if (key == ']' || key == 'P' || key == '^' ||
                   key == '_' || key == 'X') {
            *state = CONTROL_STRING;
        } else if (key != 27) {
            *state = NORMAL_INPUT;
            return 0;
        }

        return 1;

    case ESCAPE_SEQUENCE:
        if (key >= 0x40 && key <= 0x7e)
            *state = NORMAL_INPUT;
        else if (key < 0x20 || key > 0x3f)
            *state = key == 27 ? AFTER_ESCAPE : NORMAL_INPUT;

        return 1;

    case CONTROL_STRING:
    case STRING_ESCAPE:
        if (key == 7 || (*state == STRING_ESCAPE && key == '\\'))
            *state = NORMAL_INPUT;
        else
            *state = key == 27 ? STRING_ESCAPE : CONTROL_STRING;

        return 1;
    }

    return 0;
}

static void redrawLine(const unsigned char *line, size_t length)
{
    if (!isatty(STDERR_FILENO))
        return;

    size_t width = 76;

#ifdef TIOCGWINSZ
    struct winsize window;

    if (ioctl(STDERR_FILENO, TIOCGWINSZ, &window) == 0 &&
        window.ws_col > 0)
        width = window.ws_col - 1;
#endif

    size_t start = length > width ? length - width : 0;

    fprintf(stderr, "\r\033[2K%.*s",
            (int)(length - start), (const char *)line + start);
    fflush(stderr);
}

static int editInput(int connection, const struct termios *original)
{
    unsigned char line[LINE_LIMIT + 1];
    size_t length = 0;
    enum EscapeState state = NORMAL_INPUT;

    while (!inputSignal) {
        struct pollfd input = {STDIN_FILENO, POLLIN, 0};
        int ready = poll(&input, 1, 100);

        if (ready == 0)
            continue;

        if (ready < 0) {
            if (errno == EINTR)
                continue;

            perror("poll stdin");
            return EXIT_FAILURE;
        }

        if (inputSignal)
            break;

        unsigned char key;
        ssize_t count = read(STDIN_FILENO, &key, 1);

        if (count == 0)
            break;

        if (count < 0) {
            if (errno == EINTR)
                continue;

            perror("read stdin");
            return EXIT_FAILURE;
        }

        if (key == 3) {
            inputSignal = SIGINT;
            break;
        }

        if (filterEscape(&state, key))
            continue;

        if (key == 4) {
            if (length == 0)
                break;

            fputc('\a', stderr);
        } else if (key == 8 || key == 127 ||
                   (original->c_cc[VERASE] != _POSIX_VDISABLE &&
                    key == original->c_cc[VERASE])) {
            if (length > 0)
                length--;

            redrawLine(line, length);
        } else if (key == 21) {
            length = 0;
            redrawLine(line, length);
        } else if (key == '\n' || key == '\r') {
            fputc('\n', stderr);
            line[length++] = '\n';

            if (writeAll(connection, line, length) == -1) {
                perror("write socket");
                return EXIT_FAILURE;
            }

            length = 0;
        } else if (key >= 32 && key <= 126) {
            if (length < LINE_LIMIT) {
                line[length++] = key;
                redrawLine(line, length);
            } else {
                fputc('\a', stderr);
            }
        }

        fflush(stderr);
    }

    fputc('\n', stderr);

    return inputSignal
         ? 128 + (int)inputSignal
         : EXIT_SUCCESS;
}

static int sendTerminalInput(int connection)
{
    struct termios original;

    if (tcgetattr(STDIN_FILENO, &original) == -1) {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    struct sigaction action = {0};
    action.sa_handler = handleInputSignal;
    sigemptyset(&action.sa_mask);

    int signals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};

    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); i++) {
        if (sigaction(signals[i], &action, NULL) == -1) {
            perror("sigaction");
            return EXIT_FAILURE;
        }
    }

    if (inputSignal)
        return 128 + (int)inputSignal;

    struct termios settings = original;

    settings.c_lflag &= (tcflag_t)~(ICANON | ECHO | ECHONL |
                                  IEXTEN);
    settings.c_iflag &= (tcflag_t)~(IXON | IXOFF | ISTRIP |
                                  INLCR | IGNCR);
    settings.c_iflag |= ICRNL;
    settings.c_cc[VMIN] = 1;
    settings.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &settings) == -1) {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }

    fprintf(stderr,
            "english text, max %d chars. "
            "ctrl+d on empty line to quit\n",
            LINE_LIMIT);

    int status = editInput(connection, &original);
    int result;

    do {
        result = tcsetattr(STDIN_FILENO, TCSAFLUSH, &original);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        perror("restore terminal");
        return EXIT_FAILURE;
    }

    return status;
}

#endif
