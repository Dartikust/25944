#if defined(__sun)
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define SOCKET_PATH "./task31.sock"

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

static int forward_input(int server, bool interactive)
{
    unsigned char buffer[256];
    enum escape_state state = TEXT;
    bool done = false;

    while (!done) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof buffer);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            perror("read stdin");
            return EXIT_FAILURE;
        }
        if (count == 0) {
            break;
        }

        size_t length = (size_t)count;
        if (interactive) {
            length = 0;
            for (ssize_t i = 0; i < count; ++i) {
                unsigned char byte = buffer[i];
                if (byte == 3 || byte == 4) {
                    done = true;
                    break;
                }
                if (terminal_text(byte, &state)) {
                    buffer[length++] = byte;
                }
            }
            if (write_all(STDOUT_FILENO, buffer, length) == -1) {
                perror("write stdout");
                return EXIT_FAILURE;
            }
        }

        if (write_all(server, buffer, length) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}

static int send_demo(int server, const char *alphabet)
{
    unsigned char line[65];
    size_t alphabet_length = strlen(alphabet);
    for (size_t i = 0; i < sizeof line - 1; ++i) {
        line[i] = (unsigned char)alphabet[i % alphabet_length];
    }
    line[sizeof line - 1] = '\n';

    for (int i = 0; i < 40; ++i) {
        if (write_all(server, line, sizeof line) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
        struct timespec delay = {.tv_nsec = 50000000};
        while (nanosleep(&delay, &delay) == -1) {
            if (errno != EINTR) {
                perror("nanosleep");
                return EXIT_FAILURE;
            }
        }
    }
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    const char *alphabet = NULL;
    if (argc == 2 && strcmp(argv[1], "letters") == 0) {
        alphabet = "AbCdEfGhIjKlMnOpQrStUvWxYz";
    } else if (argc == 2 && strcmp(argv[1], "digits") == 0) {
        alphabet = "0123456789";
    } else if (argc != 1) {
        fprintf(stderr, "Usage: %s [letters|digits]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = SOCKET_PATH
    };

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal SIGPIPE");
        return EXIT_FAILURE;
    }
    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }
    if (connect(server, (const struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect " SOCKET_PATH);
        close(server);
        return EXIT_FAILURE;
    }

    bool interactive = alphabet == NULL && isatty(STDIN_FILENO) != 0;
    if (interactive && setup_terminal() == -1) {
        perror("setup terminal");
        close(server);
        return EXIT_FAILURE;
    }

    int result = alphabet == NULL ? forward_input(server, interactive)
                                  : send_demo(server, alphabet);
    if (interactive && tcsetattr(STDIN_FILENO, TCSANOW, &original_terminal) == -1) {
        perror("restore terminal");
        result = EXIT_FAILURE;
    }
    close(server);
    return result;
}
