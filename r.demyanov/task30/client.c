#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

static struct termios original_terminal;

static void restore_terminal_and_exit(int signo)
{
    tcsetattr(STDIN_FILENO, TCSANOW, &original_terminal);
    _exit(128 + signo);
}

static int setup_terminal(void)
{
    if (tcgetattr(STDIN_FILENO, &original_terminal) == -1) {
        return -1;
    }

    struct sigaction action = {.sa_handler = restore_terminal_and_exit};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        return -1;
    }

    struct termios mode = original_terminal;
    mode.c_lflag &= ~(ICANON | ECHO | IEXTEN | ISIG);
    mode.c_iflag &= ~(IXON | IXOFF);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    return tcsetattr(STDIN_FILENO, TCSANOW, &mode);
}

enum escape_state { TEXT, ESCAPE, CSI, SS3 };

static bool terminal_text(unsigned char byte, enum escape_state *state)
{
    if (byte == '\033') {
        *state = ESCAPE;
        return false;
    }
    switch (*state) {
    case ESCAPE:
        *state = byte == '[' ? CSI : byte == 'O' ? SS3 : TEXT;
        return false;
    case CSI:
    case SS3:
        if (byte >= 0x40 && byte <= 0x7e) {
            *state = TEXT;
        }
        return false;
    case TEXT:
        return byte == '\n' || byte == '\t' || (byte >= ' ' && byte != 127);
    }
    return false;
}

static int write_all(int fd, const unsigned char *data, size_t length)
{
    for (size_t offset = 0; offset < length;) {
        ssize_t count = write(fd, data + offset, length - offset);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return -1;
        }
        offset += (size_t)count;
    }
    return 0;
}

static int send_all(int server, const void *data, size_t length)
{
    const unsigned char *buffer = data;
    for (size_t offset = 0; offset < length;) {
        ssize_t sent = send(server, buffer + offset, length - offset, 0);
        if (sent == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("send");
            return EXIT_FAILURE;
        }
        offset += (size_t)sent;
    }
    return EXIT_SUCCESS;
}

static int send_line(int server)
{
    char buffer[4096];

    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof buffer);
        if (count == 0) {
            return EXIT_SUCCESS;
        }
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read stdin");
            return EXIT_FAILURE;
        }

        const char *newline = memchr(buffer, '\n', (size_t)count);
        if (newline != NULL) {
            return send_all(server, buffer, (size_t)(newline - buffer) + 1);
        }
        if (send_all(server, buffer, (size_t)count) != EXIT_SUCCESS) {
            return EXIT_FAILURE;
        }
    }
}

static int send_terminal_line(int server)
{
    size_t capacity = 256;
    size_t length = 0;
    unsigned char *line = malloc(capacity);
    if (line == NULL) {
        perror("malloc");
        return EXIT_FAILURE;
    }

    enum escape_state state = TEXT;
    int result = EXIT_SUCCESS;
    for (;;) {
        int input = getchar();
        if (input == EOF) {
            if (ferror(stdin)) {
                perror("read stdin");
                result = EXIT_FAILURE;
            }
            break;
        }
        unsigned char byte = (unsigned char)input;
        if (byte == 3) {
            result = 130;
            break;
        }
        if (byte == 4) {
            break;
        }
        if (state == TEXT && (byte == original_terminal.c_cc[VERASE] ||
                             byte == 8 || byte == 127)) {
            if (length != 0) {
                do {
                    --length;
                } while (length > 0 && (line[length] & 0xc0) == 0x80);
                if (write_all(STDOUT_FILENO, (const unsigned char *)"\b \b", 3) == -1) {
                    perror("write stdout");
                    result = EXIT_FAILURE;
                    break;
                }
            }
            continue;
        }
        if (byte != '\n' && !terminal_text(byte, &state)) {
            continue;
        }

        if (length == capacity) {
            if (capacity > SIZE_MAX / 2) {
                fputs("Input line is too long\n", stderr);
                result = EXIT_FAILURE;
                break;
            }
            unsigned char *larger = realloc(line, capacity * 2);
            if (larger == NULL) {
                perror("realloc");
                result = EXIT_FAILURE;
                break;
            }
            line = larger;
            capacity *= 2;
        }
        line[length++] = byte;
        if (write_all(STDOUT_FILENO, &byte, 1) == -1) {
            perror("write stdout");
            result = EXIT_FAILURE;
            break;
        }
        if (byte == '\n') {
            break;
        }
    }

    if (result == EXIT_SUCCESS) {
        result = send_all(server, line, length);
    }
    free(line);
    return result;
}

int main(void)
{
    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = "./task30.sock"
    };

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }

    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (connect(server, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect ./task30.sock");
        close(server);
        return EXIT_FAILURE;
    }

    bool interactive = isatty(STDIN_FILENO) != 0;
    if (interactive && setup_terminal() == -1) {
        perror("setup terminal");
        close(server);
        return EXIT_FAILURE;
    }
    int result = interactive ? send_terminal_line(server) : send_line(server);
    if (interactive && tcsetattr(STDIN_FILENO, TCSANOW, &original_terminal) == -1) {
        perror("restore terminal");
        result = EXIT_FAILURE;
    }
    close(server);
    return result;
}
